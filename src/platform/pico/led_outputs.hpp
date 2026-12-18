#pragma once

#include <array>
#include <cstdint>

#include <hardware/pio.h>

#include "configuration.hpp"
#include "output_device.hpp"

class LedOutputs final : public pled::OutputDevice {
public:
  LedOutputs() = default;
  ~LedOutputs() override;
  LedOutputs(const LedOutputs&)            = delete;
  LedOutputs& operator=(const LedOutputs&) = delete;

  void initialize();
  [[nodiscard]] pled::Resources resources() const override;
  [[nodiscard]] bool idle(std::uint64_t now_us) override;
  [[nodiscard]] bool activate(const pled::Configuration& config) override;
  void release(const pled::Configuration& config) override;
  void frame(const pled::Configuration& config, std::uint64_t elapsed_ms, std::uint8_t enabled_outputs) override;

private:
  struct Bus {
    int sm{-1};
    int dma{-1};
    std::array<std::uint32_t, pled::max_pixels + 4> words{};
    bool transmitting{};
    std::uint64_t drained_us{};
  };

  // Use the third RP2350 PIO block. Reservations respect SDK claims made by other components.
  PIO pio_{pio2};
  std::array<int, 3> offsets_{-1, -1, -1};
  std::array<Bus, pled::max_buses> buses_{};
  unsigned available_{};
  std::uint32_t owned_pins_{};
  std::uint16_t owned_slices_{};

  void release_programs();
  [[nodiscard]] bool setup_bus(Bus& bus, const pled::Output& output);
};
