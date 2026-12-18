#pragma once

#include <array>
#include <cstdint>

#include "color.hpp"

namespace pled {
  enum class EffectKind {
    Fixed,
    Blink,
    Fade,
    Rainbow,
    Chase,
    Sequence,
  };

  struct Effect {
    EffectKind kind{EffectKind::Fixed};
    Color color{};
    Color target{};
    std::uint32_t period_ms{1000};
    std::uint8_t brightness{255};
    std::uint8_t trail{128}; // Fraction of the previous pixel's intensity.
    std::array<Color, 8> steps{};
    std::uint8_t step_count{};
  };

  [[nodiscard]] bool valid(const Effect& effect);
  [[nodiscard]] Color render(const Effect& effect,
                             std::uint64_t elapsed_ms,
                             unsigned pixel,
                             unsigned count,
                             std::uint8_t global_brightness);
} // namespace pled
