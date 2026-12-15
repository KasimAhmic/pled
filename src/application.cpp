#include "application.hpp"

#include <array>
#include <cmath>
#include <cstdint>

#include <hardware/pio.h>
#include <pico/time.h>

#include "platform/pico/file_system.hpp"
#include "ws2812.pio.h"

Application::Application(FileSystem& fs,
                         const std::uint32_t led_pin,
                         const float frequency,
                         const std::uint32_t num_leds)
    : state_{
          .index = 0,
          .frame = 0,
      },
      fs_(fs),
      pio_(pio0),
      sm_(pio_claim_unused_sm(pio_, true)),
      offset_(pio_add_program(pio_, &ws2812_program)),
      num_leds_(num_leds) {
  ws2812_program_init(this->pio_, this->sm_, this->offset_, led_pin, frequency, true);
}

void Application::update() noexcept {
  if (this->num_leds_ == 0) {
    return;
  }

  const auto current_color = (this->state_.frame / State::transition_frames) % State::colors.size();

  const auto next_color = (current_color + 1) % State::colors.size();

  const auto t = static_cast<float>(this->state_.frame % State::transition_frames) / State::transition_frames;

  const auto& from = State::colors[current_color];
  const auto& to   = State::colors[next_color];

  const auto r = std::lerp(from.r, to.r, t);
  const auto g = std::lerp(from.g, to.g, t);
  const auto b = std::lerp(from.b, to.b, t);
  const auto w = std::lerp(from.w, to.w, t);

  for (std::uint32_t i = 0; i < this->num_leds_; i++) {
    const auto distance = (this->state_.index + this->num_leds_ - i) % this->num_leds_;

    const float brightness = distance < State::trail.size() ? State::trail[distance] : 0;
    const float scale      = brightness / 255.0f;

    this->put(rgbw(std::lround(r * scale), std::lround(g * scale), std::lround(b * scale), std::lround(w * scale)));
  }

  this->state_.index = (this->state_.index + 1) % this->num_leds_;
  this->state_.frame = (this->state_.frame + 1) % (State::transition_frames * State::colors.size());

  sleep_ms(State::frame_delay);
}

void Application::reset_leds() const noexcept {
  for (int i = 0; i < this->num_leds_; i++) {
    this->put(rgbw(0, 0, 0, 0));
  }
}

void Application::put(const std::uint32_t color) const noexcept { pio_sm_put_blocking(this->pio_, this->sm_, color); }
