#pragma once
#include <cstdint>

#include <lwip/tcp.h>

inline std::uint64_t time_us_64() {
  return fake_lwip::now * 1000;
}
