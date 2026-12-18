#include "led_outputs.hpp"

#include <array>
#include <cstdint>
#include <cstdio>

#include <hardware/clocks.h>
#include <hardware/dma.h>
#include <hardware/gpio.h>
#include <hardware/pio.h>
#include <hardware/pwm.h>
#include <hardware/regs/pwm.h>
#include <hardware/structs/pwm.h>
#include <pico/error.h>

#include "apa102.pio.h"
#include "color.hpp"
#include "configuration.hpp"
#include "sk6812.pio.h"
#include "ws2812.pio.h"

namespace {
  constexpr std::array<const pio_program_t*, 3> programs{&ws2812_program, &sk6812_program, &apa102_program};

  unsigned program_index(pled::Protocol protocol) {
    switch (protocol) {
    case pled::Protocol::Apa102: {
      return 2;
    }

    case pled::Protocol::Sk6812: {
      return 1;
    }

    default: {
      return 0;
    }
    }
  }
} // namespace

void LedOutputs::initialize() {
  if (pio_get_gpio_base(this->pio_) != 0 || this->offsets_[0] >= 0) {
    return;
  }

  for (unsigned program_index = 0; program_index < programs.size(); ++program_index) {
    this->offsets_[program_index] = pio_add_program(this->pio_, programs[program_index]);

    if (this->offsets_[program_index] < 0) {
      this->release_programs();

      return;
    }
  }

  for (auto& bus : this->buses_) {
    bus.sm = pio_claim_unused_sm(this->pio_, false);

    if (bus.sm < 0) {
      break;
    }

    bus.dma = dma_claim_unused_channel(false);

    if (bus.dma < 0) {
      pio_sm_unclaim(this->pio_, bus.sm);
      bus.sm = -1;
      break;
    }

    ++this->available_;
  }

  if (!this->available_) {
    this->release_programs();
  }
}

LedOutputs::~LedOutputs() {
  for (auto& bus : this->buses_) {
    if (bus.dma >= 0) {
      dma_channel_cleanup(bus.dma);
      dma_channel_unclaim(bus.dma);
    }

    if (bus.sm >= 0) {
      pio_sm_set_enabled(this->pio_, bus.sm, false);
      pio_sm_unclaim(this->pio_, bus.sm);
    }
  }

  this->release_programs();
}

void LedOutputs::release_programs() {
  for (unsigned program_index = 0; program_index < this->offsets_.size(); ++program_index) {
    if (this->offsets_[program_index] >= 0) {
      pio_remove_program(this->pio_, programs[program_index], this->offsets_[program_index]);
      this->offsets_[program_index] = -1;
    }
  }
}

pled::Resources LedOutputs::resources() const {
  pled::Resources result{.buses = this->available_};

  for (unsigned gpio = 0; gpio < 29; ++gpio) {
    if (!pled::header_pin(gpio) || (this->owned_pins_ & (1u << gpio)) != 0) {
      continue;
    }

    if (gpio_get_function(gpio) != GPIO_FUNC_NULL) {
      result.reserved_gpio |= 1u << gpio;
    }

    const auto slice = pwm_gpio_to_slice_num(gpio);

    if (!(this->owned_slices_ & (1u << slice)) && (pwm_hw->slice[slice].csr & PWM_CH0_CSR_EN_BITS)) {
      result.reserved_pwm_channels |= static_cast<std::uint16_t>(3u << (2 * slice));
    }

    if (gpio_get_function(gpio) == GPIO_FUNC_PWM && !(this->owned_slices_ & (1u << slice))) {
      result.reserved_pwm_channels |= static_cast<std::uint16_t>(3u << (2 * slice));
    }
  }

  return result;
}

bool LedOutputs::idle(std::uint64_t now_us) {
  bool ready = true;

  for (auto& bus : this->buses_) {
    if (!bus.transmitting) {
      continue;
    }

    if (dma_channel_is_busy(bus.dma) || !pio_sm_is_tx_fifo_empty(this->pio_, bus.sm)) {
      ready = false;
      continue;
    }

    if (!bus.drained_us) {
      bus.drained_us = now_us;
    }

    // The final word may still be shifting after FIFO empty. Allow its full time plus the reset interval.
    if (now_us - bus.drained_us < 400) {
      ready = false;
      continue;
    }

    bus.transmitting = false;
  }

  return ready;
}

bool LedOutputs::setup_bus(Bus& bus, const pled::Output& output) {
  const auto index  = program_index(output.protocol);
  const auto offset = static_cast<unsigned>(this->offsets_[index]);
  pio_sm_config config{};
  unsigned hz{};

  if (index == 2) {
    config = apa102_program_get_default_config(offset);
    sm_config_set_out_pins(&config, output.pins[0], 1);
    sm_config_set_sideset_pins(&config, output.pins[1]);
    hz = 4000000; // Two instructions per bit.
  } else {
    config = index == 0 ? ws2812_program_get_default_config(offset) : sk6812_program_get_default_config(offset);
    sm_config_set_sideset_pins(&config, output.pins[0]);
    hz = index == 0 ? 8000000 : 9600000;
  }

  sm_config_set_clkdiv(&config, static_cast<float>(clock_get_hz(clk_sys)) / static_cast<float>(hz));
  sm_config_set_out_shift(&config, false, true, index == 0 ? 24 : 32);
  sm_config_set_fifo_join(&config, PIO_FIFO_JOIN_TX);

  if (pio_sm_init(this->pio_, bus.sm, offset, &config) != PICO_OK) {
    return false;
  }

  for (auto pin : output.pins) {
    if (pin == pled::no_pin) {
      continue;
    }

    pio_sm_set_pins_with_mask(this->pio_, bus.sm, 0, 1u << pin);

    if (pio_sm_set_consecutive_pindirs(this->pio_, bus.sm, pin, 1, true) != PICO_OK) {
      return false;
    }

    pio_gpio_init(this->pio_, pin);
    this->owned_pins_ |= 1u << pin;
  }

  pio_sm_set_enabled(this->pio_, bus.sm, true);

  return true;
}

bool LedOutputs::activate(const pled::Configuration& config) {
  if (pled::validate(config, this->resources())) {
    return false;
  }

  unsigned digital_bus = 0;

  for (unsigned output_index = 0; output_index < config.output_count; ++output_index) {
    const auto& output = config.outputs[output_index];

    if (pled::geometry(output.protocol)->addressable) {
      if (!this->setup_bus(this->buses_[digital_bus++], output)) {
        this->release(config);

        return false;
      }

      continue;
    }

    for (auto pin : output.pins) {
      if (pin == pled::no_pin) {
        continue;
      }

      gpio_init(pin);
      gpio_put(pin, output.active_low);
      gpio_set_dir(pin, GPIO_OUT);
      this->owned_pins_ |= 1u << pin;

      if (output.drive == pled::Drive::Pwm) {
        const auto slice = pwm_gpio_to_slice_num(pin);

        if ((this->owned_slices_ & (1u << slice)) == 0) {
          auto settings = pwm_get_default_config();
          pwm_config_set_wrap(&settings, 4095);
          pwm_config_set_clkdiv(&settings, static_cast<float>(clock_get_hz(clk_sys)) / 4096000.0f);
          pwm_init(slice, &settings, false);
          this->owned_slices_ |= static_cast<std::uint16_t>(1u << slice);
        }

        pwm_set_gpio_level(pin, output.active_low ? 4096 : 0);
        gpio_set_function(pin, GPIO_FUNC_PWM);
      }
    }
  }

  // Latch all inactive compare levels before the first wrap, including both channels of a shared slice.
  for (unsigned slice = 0; slice < 8; ++slice) {
    if (this->owned_slices_ & (1u << slice)) {
      pwm_set_enabled(slice, true);
    }
  }

  return true;
}

void LedOutputs::release(const pled::Configuration& config) {
  for (unsigned output_index = 0; output_index < config.output_count; ++output_index) {
    const auto& output = config.outputs[output_index];

    for (auto pin : output.pins) {
      if (pin != pled::no_pin && (this->owned_pins_ & (1u << pin))) {
        gpio_put(pin, output.active_low);
        gpio_set_dir(pin, GPIO_OUT);
        gpio_set_function(pin, GPIO_FUNC_SIO);
        gpio_disable_pulls(pin);

        if (output.active_low) {
          gpio_pull_up(pin);
        } else {
          gpio_pull_down(pin);
        }

        gpio_deinit(pin);
      }
    }
  }

  for (unsigned slice = 0; slice < 8; ++slice) {
    if (this->owned_slices_ & (1u << slice)) {
      pwm_set_enabled(slice, false);
    }
  }

  for (unsigned bus_index = 0; bus_index < this->available_; ++bus_index) {
    pio_sm_set_enabled(this->pio_, this->buses_[bus_index].sm, false);
  }

  this->owned_pins_   = 0;
  this->owned_slices_ = 0;
}

void LedOutputs::frame(const pled::Configuration& config, std::uint64_t elapsed_ms, std::uint8_t enabled_outputs) {
  unsigned digital_bus = 0;

  for (unsigned output_index = 0; output_index < config.output_count; ++output_index) {
    const auto& output = config.outputs[output_index];
    const auto type    = *pled::geometry(output.protocol);

    const bool off = (enabled_outputs & (1u << output_index)) == 0;

    if (!type.addressable) {
      const auto color = off ? pled::Color{} : pled::render_pixel(config, output_index, 0, elapsed_ms);
      const std::array values{color.red, color.green, color.blue, color.white};

      for (unsigned channel_index = 0; channel_index < type.pins; ++channel_index) {
        const auto level = values[channel_index];

        if (output.drive == pled::Drive::Digital) {
          gpio_put(output.pins[channel_index], (level != 0) != output.active_low);
        } else {
          const unsigned duty = (level * 4096u + 127u) / 255u;
          pwm_set_gpio_level(output.pins[channel_index],
                             static_cast<std::uint16_t>(output.active_low ? 4096u - duty : duty));
        }
      }

      continue;
    }

    auto& bus        = this->buses_[digital_bus++];
    const auto words = pled::encode_frame(config, output_index, elapsed_ms, off, bus.words);

    if (!words) {
      // Only validated configurations reach this driver. Keep the bus idle on an internal encoding failure.
      std::puts("LED frame encoding failed.");
      continue;
    }

    auto settings = dma_channel_get_default_config(bus.dma);
    channel_config_set_transfer_data_size(&settings, DMA_SIZE_32);
    channel_config_set_read_increment(&settings, true);
    channel_config_set_write_increment(&settings, false);
    channel_config_set_dreq(&settings, pio_get_dreq(this->pio_, bus.sm, true));
    dma_channel_configure(bus.dma, &settings, &this->pio_->txf[bus.sm], bus.words.data(), *words, true);
    bus.transmitting = true;
    bus.drained_us   = 0;
  }
}
