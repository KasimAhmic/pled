#pragma once

#include <cstdint>

namespace pled {
  struct Color {
    std::uint8_t red{}, green{}, blue{}, white{};
    bool operator==(const Color&) const = default;
  };

  [[nodiscard]] constexpr std::uint8_t scale(std::uint8_t intensity, std::uint8_t brightness) {
    return static_cast<std::uint8_t>((static_cast<unsigned>(intensity) * brightness + 127u) / 255u);
  }

  [[nodiscard]] constexpr Color dim(Color color, std::uint8_t brightness) {
    return {scale(color.red, brightness),
            scale(color.green, brightness),
            scale(color.blue, brightness),
            scale(color.white, brightness)};
  }
} // namespace pled
