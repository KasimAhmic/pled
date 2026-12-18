#pragma once

#include <cstddef>
#include <cstdio>

inline char* ip4addr_ntoa_r(const unsigned*, char* output, int size) {
  const int written = std::snprintf(output, static_cast<std::size_t>(size), "10.0.0.1");

  return written >= 0 && written < size ? output : nullptr;
}
