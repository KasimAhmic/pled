#pragma once

#include <cstdint>
#include <optional>

#include "configuration.hpp"
#include "output_device.hpp"

class Application {
public:
  explicit Application(pled::OutputDevice& outputs)
      : outputs_(outputs) {}

  ~Application();
  Application(const Application&)            = delete;
  Application& operator=(const Application&) = delete;

  [[nodiscard]] std::optional<pled::Error> apply(const pled::Configuration& candidate);
  void update(std::uint64_t now_us, std::optional<std::uint64_t> unix_time_us = std::nullopt);

  [[nodiscard]] bool busy() const {
    return this->phase_ != Phase::Running;
  }

  [[nodiscard]] bool rollback_failed() const {
    return this->rollback_failed_;
  }

  [[nodiscard]] bool last_apply_ok() const {
    return this->applied_;
  }

  [[nodiscard]] pled::Resources resources() const {
    return this->outputs_.resources();
  }

private:
  enum class Phase { Running, Blank, SwitchOutputs };
  pled::OutputDevice& outputs_;
  std::uint64_t now_{};
  pled::Configuration active_{};
  pled::Configuration pending_{};
  std::uint64_t started_{};
  std::uint64_t last_frame_{};
  std::uint64_t requested_{};
  Phase phase_{Phase::Running};
  bool applied_{};
  bool rollback_failed_{};
};
