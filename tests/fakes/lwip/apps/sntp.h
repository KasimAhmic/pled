#pragma once

inline constexpr unsigned SNTP_OPMODE_POLL = 0;

namespace fake_sntp {
  inline unsigned starts{};
  inline unsigned mode{};
  inline bool available{};
} // namespace fake_sntp

inline void sntp_setoperatingmode(unsigned mode) {
  fake_sntp::mode = mode;
}

inline void sntp_init() {
  ++fake_sntp::starts;
}

inline bool sntp_enabled() {
  return fake_sntp::available;
}
