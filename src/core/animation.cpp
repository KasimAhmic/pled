#include "animation.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "color.hpp"

namespace {
  pled::Color blend(pled::Color from, pled::Color to, unsigned position, unsigned length) {
    const auto channel = [=](unsigned start_level, unsigned end_level) {
      return static_cast<std::uint8_t>((start_level * (length - position) + end_level * position + length / 2u) /
                                       length);
    };

    return {channel(from.red, to.red),
            channel(from.green, to.green),
            channel(from.blue, to.blue),
            channel(from.white, to.white)};
  }

  constexpr std::array<pled::Color, 6> rainbow{
      {{255, 0, 0}, {255, 255, 0}, {0, 255, 0}, {0, 255, 255}, {0, 0, 255}, {255, 0, 255}}};

  template <std::size_t palette_size>
  pled::Color palette(const std::array<pled::Color, palette_size>& colors,
                      unsigned size,
                      unsigned phase,
                      unsigned period) {
    const unsigned index = phase * size / period;

    return blend(colors[index], colors[(index + 1) % size], phase * size % period, period);
  }
} // namespace

namespace pled {
  bool valid(const Effect& effect) {
    if (effect.period_ms == 0 || effect.period_ms > 60000 || effect.step_count > effect.steps.size()) {
      return false;
    }

    switch (effect.kind) {
    case EffectKind::Sequence: {
      return effect.step_count > 0;
    }

    case EffectKind::Fixed:
    case EffectKind::Blink:
    case EffectKind::Fade:
    case EffectKind::Rainbow:
    case EffectKind::Chase: {
      return effect.step_count == 0;
    }
    }

    return false;
  }

  Color render(const Effect& effect,
               std::uint64_t elapsed_ms,
               unsigned pixel,
               unsigned count,
               std::uint8_t global_brightness) {
    if (!valid(effect) || pixel >= count) {
      return {};
    }

    const auto phase = static_cast<unsigned>(elapsed_ms % effect.period_ms);
    Color color      = effect.color;

    switch (effect.kind) {
    case EffectKind::Fixed: {
      break;
    }

    case EffectKind::Blink: {
      if (2 * phase >= effect.period_ms) {
        return {};
      }

      break;
    }

    case EffectKind::Fade: {
      color = blend(color,
                    effect.target,
                    2 * std::min<std::uint32_t>(phase, effect.period_ms - phase),
                    effect.period_ms);
      break;
    }

    case EffectKind::Rainbow: {
      color = palette(rainbow, rainbow.size(), phase, effect.period_ms);
      break;
    }

    case EffectKind::Chase: {
      const auto head     = static_cast<unsigned>(static_cast<std::uint64_t>(phase) * count / effect.period_ms);
      const auto distance = head >= pixel ? head - pixel : count - (pixel - head);
      // Cap trail length so render cost per pixel is independent of strip length.
      if (distance > 16) {
        return {};
      }

      for (unsigned trail_step = 0; trail_step < distance; ++trail_step) {
        color = dim(color, effect.trail);
      }

      break;
    }

    case EffectKind::Sequence: {
      color = palette(effect.steps, effect.step_count, phase, effect.period_ms);
      break;
    }
    }

    return dim(dim(color, effect.brightness), global_brightness);
  }

} // namespace pled
