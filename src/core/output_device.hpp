#pragma once

#include <cstdint>

#include "configuration.hpp"

namespace pled {
  class OutputDevice {
  public:
    virtual ~OutputDevice()                                                                                 = default;
    [[nodiscard]] virtual Resources resources() const                                                       = 0;
    [[nodiscard]] virtual bool idle(std::uint64_t now_us)                                                   = 0;
    [[nodiscard]] virtual bool activate(const Configuration& config)                                        = 0;
    virtual void release(const Configuration& config)                                                       = 0;
    virtual void frame(const Configuration& config, std::uint64_t elapsed_ms, std::uint8_t enabled_outputs) = 0;
  };
} // namespace pled
