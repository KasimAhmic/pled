#pragma once

#include <cstdint>

#include "hardware/flash.h"

inline constexpr const char* WIFI_SSID     = "AhmicWifi";
inline constexpr const char* WIFI_PASSWORD = "kasim1995";

inline constexpr std::uint32_t FS_SIZE        = 2 * 1024 * 1024;
inline constexpr std::uint32_t FS_OFFSET      = PICO_FLASH_SIZE_BYTES - FS_SIZE;
inline constexpr std::uint32_t FS_BLOCK_SIZE  = FLASH_SECTOR_SIZE;
inline constexpr std::uint32_t FS_BLOCK_COUNT = FS_SIZE / FS_BLOCK_SIZE;

static_assert(FS_SIZE <= PICO_FLASH_SIZE_BYTES);
static_assert(FS_OFFSET % FLASH_SECTOR_SIZE == 0);
static_assert(FS_SIZE % FLASH_SECTOR_SIZE == 0);
