#pragma once

#include <cstdint>
#include <optional>

#include "ntp_hooks.h"

// lwIP owns one polling SNTP client. Its callbacks run on the application core.
class NtpClient {
public:
  static NtpClient& instance();
  NtpClient(const NtpClient&)            = delete;
  NtpClient& operator=(const NtpClient&) = delete;

  void start();
  [[nodiscard]] std::optional<std::uint64_t> unix_time_us() const;

private:
  NtpClient() = default;
  friend void pled_ntp_set_time(std::uint32_t seconds, std::uint32_t micros);
  bool started_{};
  std::uint64_t next_start_attempt_us_{};
  std::optional<std::uint64_t> synced_unix_us_;
  std::uint64_t synced_uptime_us_{};
};
