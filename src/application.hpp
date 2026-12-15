#pragma once

#include <cstdint>

#include <hardware/pio.h>

#include "platform/pico/file_system.hpp"

constexpr std::uint32_t rgbw(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t w) {
  return (std::uint32_t{g} << 24) | (std::uint32_t{r} << 16) | (std::uint32_t{b} << 8) | std::uint32_t{w};
}

class Application {
public:
  explicit Application(FileSystem& fs, std::uint32_t led_pin, float frequency, std::uint32_t num_leds);
  ~Application() = default;

  void update() noexcept;
  void reset_leds() const noexcept;

private:
  struct Color {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t w;
  };

  struct State {
    std::uint32_t index;
    std::uint32_t frame;
    static constexpr std::array<std::uint8_t, 4> trail{16, 8, 4, 2};
    static constexpr std::array<Color, 4> colors{{
        {255, 0, 0, 0}, // Red
        {0, 0, 255, 0}, // Blue
        {0, 255, 0, 0}, // Green
        {0, 0, 0, 255}  // Warm white
    }};
    static constexpr std::uint32_t frame_delay       = 50;
    static constexpr std::uint32_t transition_frames = 60;
  };

  State state_;
  FileSystem& fs_;
  PIO pio_;
  std::uint32_t sm_;
  std::uint32_t offset_;
  std::uint32_t num_leds_;

  void put(std::uint32_t color) const noexcept;
};
