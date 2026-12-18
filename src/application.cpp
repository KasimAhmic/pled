#include "application.hpp"

#include <cstdint>
#include <optional>

#include "configuration.hpp"
#include "schedule.hpp"

Application::~Application() {
  this->outputs_.release(this->active_);
}

std::optional<pled::Error> Application::apply(const pled::Configuration& candidate) {
  if (this->busy()) {
    return pled::Error{"busy"};
  }

  if (const auto error = pled::validate(candidate, this->resources())) {
    return error;
  }

  this->pending_         = candidate;
  this->applied_         = false;
  this->requested_       = this->now_;
  this->rollback_failed_ = false;
  this->phase_           = Phase::Blank;

  return std::nullopt;
}

void Application::update(std::uint64_t now, std::optional<std::uint64_t> unix_time_us) {
  this->now_ = now;

  if (!this->outputs_.idle(now)) {
    if (this->busy() && now - this->requested_ >= 100000) {
      this->phase_   = Phase::Running;
      this->applied_ = false;
    }

    return;
  }

  if (this->phase_ == Phase::Blank) {
    this->outputs_.frame(this->active_, 0, 0);

    this->phase_ = Phase::SwitchOutputs;

    return;
  }

  if (this->phase_ == Phase::SwitchOutputs) {
    this->outputs_.release(this->active_);

    if (this->outputs_.activate(this->pending_)) {
      this->active_  = this->pending_;
      this->applied_ = true;
      this->started_ = now;
    } else if (!this->outputs_.activate(this->active_)) {
      // An external peripheral took ownership while we were switching. Leave pins inactive.
      this->rollback_failed_     = true;
      this->active_.output_count = 0;
      this->active_.region_count = 0;
    }

    this->phase_ = Phase::Running;
    this->outputs_.frame(this->active_, 0, 0);
    this->last_frame_ = now;

    return;
  }

  if (now - this->last_frame_ >= 20000u) {
    const auto minute = pled::local_minute(this->active_.zone, unix_time_us);
    std::uint8_t enabled{};

    for (unsigned index = 0; index < this->active_.output_count; ++index) {
      if (pled::output_enabled(this->active_.global_schedule, this->active_.outputs[index].schedule, minute)) {
        enabled |= static_cast<std::uint8_t>(1u << index);
      }
    }

    this->outputs_.frame(this->active_, (now - this->started_) / 1000, enabled);
    this->last_frame_ = now;
  }
}
