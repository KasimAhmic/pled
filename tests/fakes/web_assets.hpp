#pragma once
#include <cstdint>

namespace assets {
  // Transport tests only inspect negotiation. verify_firmware.py checks the actual embedded bytes.
  inline constexpr std::uint8_t index[]{'h'}, style[]{'c'}, script[]{'j'};
  inline constexpr std::uint8_t index_gzip[]{31, 139}, style_gzip[]{31, 139}, script_gzip[]{31, 139};
} // namespace assets
