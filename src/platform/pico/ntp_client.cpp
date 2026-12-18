#include "ntp_client.hpp"

#include <cstdint>
#include <optional>

#include <hardware/timer.h>
#include <lwip/apps/sntp.h>

#include "ntp_hooks.h"

NtpClient& NtpClient::instance() {
  static NtpClient client;

  return client;
}

void NtpClient::start() {
  if (this->started_) {
    return;
  }

  const auto now = time_us_64();

  if (now < this->next_start_attempt_us_) {
    return;
  }

  sntp_setoperatingmode(SNTP_OPMODE_POLL);
  sntp_init();
  this->started_               = sntp_enabled() != 0;
  this->next_start_attempt_us_ = now + 5000000;
}

std::optional<std::uint64_t> NtpClient::unix_time_us() const {
  if (!this->synced_unix_us_) {
    return std::nullopt;
  }

  return *this->synced_unix_us_ + (time_us_64() - this->synced_uptime_us_);
}

void pled_ntp_set_time(std::uint32_t seconds, std::uint32_t micros) {
  auto& client             = NtpClient::instance();
  client.synced_uptime_us_ = time_us_64();
  client.synced_unix_us_   = static_cast<std::uint64_t>(seconds) * 1000000 + micros;
}

void pled_ntp_get_time(std::uint32_t* seconds, std::uint32_t* micros) {
  // Before synchronization, uptime supplies a changing request timestamp for reply matching.
  const auto timestamp = NtpClient::instance().unix_time_us().value_or(time_us_64());

  *seconds = static_cast<std::uint32_t>(timestamp / 1000000);
  *micros  = static_cast<std::uint32_t>(timestamp % 1000000);
}
