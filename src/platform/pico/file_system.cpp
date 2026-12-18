#include "file_system.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <span>

#include <hardware/flash.h>
#include <hardware/regs/addressmap.h>
#include <lfs.h>
#include <pico/error.h>
#include <pico/flash.h>

#include "constants.hpp" // IWYU pragma: keep (checks the SDK flash geometry at compile time)
#include "flash_geometry.hpp"
#include "record_store.hpp"

// Linker-provided symbol marking the end of the firmware.
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" char __flash_binary_end;

namespace {
  bool partition_is_safe() noexcept {
    const auto firmware_end = reinterpret_cast<std::uintptr_t>(&__flash_binary_end);

    if (firmware_end < XIP_BASE || firmware_end > XIP_BASE + pled::flash::fs_offset) {
      return false;
    }

    // FLASH_DEVINFO may use the compile-time board size. Read the actual serial NOR capacity code as well.
    struct Probe {
      std::array<std::uint8_t, 4> command{0x9f, 0, 0, 0};
      std::array<std::uint8_t, 4> response{};
    } probe;

    const int result = flash_safe_execute(
        [](void* context) {
          auto& id = *static_cast<Probe*>(context);
          flash_do_cmd(id.command.data(), id.response.data(), id.command.size());
        },
        &probe,
        1000);
    static_assert(pled::flash::capacity == (1u << 22));

    return result == PICO_OK && probe.response[1] != 0 && probe.response[1] != 0xff && probe.response[3] == 22;
  }
} // namespace

FileSystem::FileSystem()
    : read_buffer_{},
      prog_buffer_{},
      lookahead_buffer_{},
      config_{.read  = FileSystem::read,
              .prog  = FileSystem::prog,
              .erase = FileSystem::erase,
              .sync  = FileSystem::sync,

              .read_size      = 1,
              .prog_size      = FLASH_PAGE_SIZE,
              .block_size     = pled::flash::sector_size,
              .block_count    = pled::flash::sector_count,
              .block_cycles   = 500,
              .cache_size     = FLASH_PAGE_SIZE,
              .lookahead_size = pled::flash::lookahead_bytes,

              .read_buffer      = this->read_buffer_.data(),
              .prog_buffer      = this->prog_buffer_.data(),
              .lookahead_buffer = this->lookahead_buffer_.data()},
      fs_{},
      mounted_{false} {}

FileSystem::~FileSystem() {
  (void)this->unmount();
}

int FileSystem::mount() noexcept {
  if (this->mounted_) {
    return LFS_ERR_OK;
  }

  if (!partition_is_safe()) {
    return LFS_ERR_INVAL;
  }

  const int result = lfs_mount(&this->fs_, &this->config_);

  this->mounted_ = result == LFS_ERR_OK;

  return result;
}

int FileSystem::unmount() noexcept {
  if (!this->mounted_) {
    return LFS_ERR_OK;
  }

  const int result = lfs_unmount(&this->fs_);

  if (result == LFS_ERR_OK) {
    this->mounted_ = false;
  }

  return result;
}

int FileSystem::format() noexcept {
  if (this->mounted_ || !partition_is_safe()) {
    return LFS_ERR_INVAL;
  }

  return lfs_format(&this->fs_, &this->config_);
}

int FileSystem::read(const lfs_config*, lfs_block_t block, lfs_off_t off, void* buffer, lfs_size_t size) {
  const auto address = pled::flash::address(block, off, size);

  if (!address || buffer == nullptr) {
    return LFS_ERR_INVAL;
  }

  const std::uint32_t addr = XIP_BASE + *address;

  std::memcpy(buffer, reinterpret_cast<const void*>(addr), size);

  return LFS_ERR_OK;
}

int FileSystem::prog(const lfs_config*, lfs_block_t block, lfs_off_t off, const void* buffer, lfs_size_t size) {
  const auto address = pled::flash::program_address(block, off, size);

  if (!address || buffer == nullptr) {
    return LFS_ERR_INVAL;
  }

  struct Operation {
    std::uint32_t offset{};
    std::array<std::uint8_t, FLASH_PAGE_SIZE> page{};
  };

  Operation operation{};
  const auto* input = static_cast<const std::uint8_t*>(buffer);

  for (lfs_size_t pos = 0; pos < size; pos += FLASH_PAGE_SIZE) {
    // LittleFS can bypass its cache on a full page. Stage every page in SRAM before disabling XIP.
    operation.offset = *address + pos;
    std::memcpy(operation.page.data(), input + pos, operation.page.size());
    const int result = flash_safe_execute(
        [](void* context) {
          const auto& op = *static_cast<const Operation*>(context);
          flash_range_program(op.offset, op.page.data(), op.page.size());
        },
        &operation,
        1000);

    if (result != PICO_OK) {
      return LFS_ERR_IO;
    }
  }

  return LFS_ERR_OK;
}

int FileSystem::erase(const lfs_config*, lfs_block_t block) {
  const auto address = pled::flash::address(block, 0, pled::flash::sector_size);

  if (!address) {
    return LFS_ERR_INVAL;
  }

  std::uint32_t offset = *address;

  const int result = flash_safe_execute(
      [](void* context) {
        const std::uint32_t addr = *static_cast<std::uint32_t*>(context);

        flash_range_erase(addr, pled::flash::sector_size);
      },
      &offset,
      1000);

  return result == PICO_OK ? LFS_ERR_OK : LFS_ERR_IO;
}

int FileSystem::sync(const lfs_config*) {
  return LFS_ERR_OK;
}

std::expected<std::size_t, int> FileSystem::read_record(pled::Record record, std::span<char> bytes) {
  if (!this->mounted_) {
    return std::unexpected(LFS_ERR_IO);
  }

  return pled::RecordStore(this->fs_).read(record, bytes);
}

int FileSystem::replace_record(pled::Record record, std::span<const char> bytes) {
  if (!this->mounted_) {
    return LFS_ERR_IO;
  }

  return pled::RecordStore(this->fs_).replace(record, bytes);
}
