#pragma once

#include <hardware/flash.h>
#include <pico.h> // IWYU pragma: keep (loads the selected board configuration)

#include "flash_geometry.hpp"

static_assert(PICO_FLASH_SIZE_BYTES == pled::flash::capacity);
static_assert(FLASH_SECTOR_SIZE == pled::flash::sector_size);
static_assert(FLASH_PAGE_SIZE == pled::flash::page_size);
