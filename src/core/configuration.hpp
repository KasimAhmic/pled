#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "animation.hpp"
#include "color.hpp"
#include "schedule.hpp"

namespace pled {
  inline constexpr unsigned max_outputs = 8;
  inline constexpr unsigned max_pixels  = 128;
  inline constexpr unsigned max_regions = 32;
  inline constexpr unsigned max_buses   = 4;
  inline constexpr unsigned no_pin      = 255;

  enum class Protocol { Single, Strip, Rgb, Rgbw, Ws2812, Sk6812, Apa102 };
  enum class Drive { Pwm, Digital };

  struct Output {
    Protocol protocol{Protocol::Ws2812};
    Drive drive{Drive::Pwm};
    std::array<std::uint8_t, 4> pins{no_pin, no_pin, no_pin, no_pin};
    std::array<char, 4> order{'G', 'R', 'B', 0};
    std::uint16_t count{1};
    std::uint8_t copies{1}; // Physically parallel loads or strips on this signal.
    bool active_low{};
    Schedule schedule{};
    Effect effect{};
  };

  struct Region {
    std::uint8_t output{};
    std::uint16_t first{};
    std::uint16_t count{};
    bool individual{};
    Effect effect{};
  };

  struct Configuration {
    std::uint8_t output_count{};
    std::uint8_t region_count{};
    std::uint8_t brightness{255};
    std::array<Output, max_outputs> outputs{};
    std::array<Region, max_regions> regions{};
    Schedule global_schedule{ScheduleMode::Device};
    ZoneId zone{};
  };

  struct Resources {
    std::uint32_t reserved_gpio{};
    std::uint16_t reserved_pwm_channels{};
    unsigned buses{};
  };

  struct Error {
    std::string_view code;
    unsigned index{};
  };

  struct Geometry {
    unsigned channels;
    unsigned pins;
    bool addressable;
  };

  [[nodiscard]] std::optional<unsigned> header_pin(unsigned gpio);
  [[nodiscard]] std::optional<Geometry> geometry(Protocol protocol);
  [[nodiscard]] std::optional<Error> validate(const Configuration& config, Resources resources);
  [[nodiscard]] Color render_pixel(const Configuration& config,
                                   unsigned output,
                                   unsigned pixel,
                                   std::uint64_t elapsed_ms);
  [[nodiscard]] std::optional<std::uint32_t> encode_pixel(const Output& output, Color color);
  [[nodiscard]] std::optional<unsigned> encode_frame(const Configuration& config,
                                                     unsigned index,
                                                     std::uint64_t elapsed_ms,
                                                     bool off,
                                                     std::span<std::uint32_t> words);
} // namespace pled
