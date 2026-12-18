#include "configuration.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "animation.hpp"
#include "color.hpp"
#include "header_pins.hpp"
#include "schedule.hpp"

namespace pled {
  std::optional<unsigned> header_pin(unsigned gpio) {
    if (gpio >= header_pins.size() || header_pins[gpio] == 0) {
      return std::nullopt;
    }

    return header_pins[gpio];
  }

  std::optional<Geometry> geometry(Protocol protocol) {
    switch (protocol) {
    case Protocol::Single:
    case Protocol::Strip: {
      return Geometry{1, 1, false};
    }

    case Protocol::Rgb: {
      return Geometry{3, 3, false};
    }

    case Protocol::Rgbw: {
      return Geometry{4, 4, false};
    }

    case Protocol::Ws2812: {
      return Geometry{3, 1, true};
    }

    case Protocol::Sk6812: {
      return Geometry{4, 1, true};
    }

    case Protocol::Apa102: {
      return Geometry{3, 2, true};
    }
    }

    return std::nullopt;
  }

  namespace {
    bool valid_order(const Output& output, Geometry type) {
      std::string_view channels = "RGBW";
      unsigned seen             = 0;

      for (unsigned channel_index = 0; channel_index < output.order.size(); ++channel_index) {
        const char letter = output.order[channel_index];

        if (!type.addressable || channel_index >= type.channels) {
          if (letter != 0) {
            return false;
          }

          continue;
        }

        const auto index = channels.find(letter);

        if (index >= type.channels || (seen & (1u << index)) != 0) {
          return false;
        }

        seen |= 1u << index;
      }

      return true;
    }
  } // namespace

  std::optional<Error> validate(const Configuration& config, Resources resources) {
    if (config.output_count > max_outputs || config.region_count > max_regions) {
      return Error{"configuration_limit"};
    }

    if (!valid_zone(config.zone) || !valid_schedule(config.global_schedule, true)) {
      return Error{"invalid_schedule"};
    }

    unsigned pixels = 0;
    unsigned buses  = 0;
    std::bitset<32> pins(resources.reserved_gpio);
    std::bitset<16> pwm(resources.reserved_pwm_channels);

    for (unsigned output_index = 0; output_index < config.output_count; ++output_index) {
      const auto& output = config.outputs[output_index];
      const auto type    = geometry(output.protocol);

      if (!type || !valid_schedule(output.schedule, false) || !valid_order(output, *type) || !valid(output.effect) ||
          (output.drive != Drive::Pwm && output.drive != Drive::Digital)) {
        return Error{"invalid_output", output_index};
      }

      if (output.copies == 0 || output.count == 0 || output.count > max_pixels - pixels ||
          (!type->addressable && output.count != 1)) {
        return Error{"pixel_limit", output_index};
      }

      pixels += output.count;

      if (type->addressable && (output.active_low || output.drive != Drive::Digital)) {
        return Error{"invalid_signaling", output_index};
      }

      if (type->addressable && ++buses > std::min(max_buses, resources.buses)) {
        return Error{"bus_limit", output_index};
      }

      for (unsigned pin_index = 0; pin_index < output.pins.size(); ++pin_index) {
        const unsigned gpio = output.pins[pin_index];

        if (pin_index >= type->pins) {
          if (gpio != no_pin) {
            return Error{"unexpected_pin", output_index};
          }

          continue;
        }

        if (!header_pin(gpio) || pins.test(gpio)) {
          return Error{"pin_conflict", output_index};
        }

        pins.set(gpio);

        if (!type->addressable && output.drive == Drive::Pwm) {
          const auto channel = gpio % 16;

          if (pwm.test(channel)) {
            return Error{"pwm_conflict", output_index};
          }

          pwm.set(channel);
        }
      }
    }

    std::array<std::bitset<max_pixels>, max_outputs> segments{};
    std::array<std::bitset<max_pixels>, max_outputs> overrides{};

    for (unsigned region_index = 0; region_index < config.region_count; ++region_index) {
      const auto& region = config.regions[region_index];

      if (region.output >= config.output_count || !valid(region.effect)) {
        return Error{"invalid_region", region_index};
      }

      const auto& output = config.outputs[region.output];

      if (!geometry(output.protocol)->addressable || region.first >= output.count || region.count == 0 ||
          region.count > output.count - region.first || (region.individual && region.count != 1)) {
        return Error{"region_range", region_index};
      }

      auto& occupied = region.individual ? overrides[region.output] : segments[region.output];

      for (unsigned pixel = region.first; pixel < region.first + region.count; ++pixel) {
        if (occupied.test(pixel)) {
          return Error{"overlap", region_index};
        }

        occupied.set(pixel);
      }
    }

    return std::nullopt;
  }

  Color render_pixel(const Configuration& config, unsigned output_index, unsigned pixel, std::uint64_t elapsed_ms) {
    if (output_index >= std::min<unsigned>(config.output_count, max_outputs) || config.region_count > max_regions) {
      return {};
    }

    const auto& output = config.outputs[output_index];

    if (pixel >= output.count) {
      return {};
    }

    const Region* selected{};

    for (unsigned region_index = 0; region_index < config.region_count; ++region_index) {
      const auto& region = config.regions[region_index];

      if (region.output == output_index && pixel >= region.first && pixel - region.first < region.count) {
        selected = &region;

        if (region.individual) {
          break;
        }
      }
    }

    if (selected) {
      return render(selected->effect, elapsed_ms, pixel - selected->first, selected->count, config.brightness);
    }

    return render(output.effect, elapsed_ms, pixel, output.count, config.brightness);
  }

  std::optional<std::uint32_t> encode_pixel(const Output& output, Color color) {
    const auto type = geometry(output.protocol);

    if (!type || !type->addressable || !valid_order(output, *type)) {
      return std::nullopt;
    }

    const std::array values{color.red, color.green, color.blue, color.white};
    std::uint32_t word = output.protocol == Protocol::Apa102 ? 0xffu : 0u;

    for (unsigned channel_index = 0; channel_index < type->channels; ++channel_index) {
      const auto index = std::string_view("RGBW").find(output.order[channel_index]);
      word             = (word << 8) | values[index];
    }

    // The single-wire PIO shifts MSB first and autopulls at 24 or 32 bits.
    return output.protocol == Protocol::Ws2812 ? word << 8 : word;
  }

  std::optional<unsigned> encode_frame(const Configuration& config,
                                       unsigned index,
                                       std::uint64_t elapsed_ms,
                                       bool off,
                                       std::span<std::uint32_t> words) {
    if (index >= max_outputs || index >= config.output_count) {
      return std::nullopt;
    }

    const auto& output = config.outputs[index];
    const auto type    = geometry(output.protocol);

    if (!type || !type->addressable || !valid_order(output, *type) || !output.count || output.count > max_pixels) {
      return std::nullopt;
    }

    const bool clocked   = output.protocol == Protocol::Apa102;
    const unsigned tail  = clocked ? (output.count + 63u) / 64u : 0u;
    const unsigned total = static_cast<unsigned>(clocked) + output.count + tail;

    if (total > words.size()) {
      return std::nullopt;
    }

    unsigned cursor = 0;

    if (clocked) {
      words[cursor++] = 0;
    }

    for (unsigned pixel_index = 0; pixel_index < output.count; ++pixel_index) {
      const auto color = off ? Color{} : render_pixel(config, index, pixel_index, elapsed_ms);
      // Protocol and permutation were checked above.
      words[cursor++]  = *encode_pixel(output, color);
    }

    std::ranges::fill(words.subspan(cursor, tail), 0xffffffffu);

    return total;
  }
} // namespace pled
