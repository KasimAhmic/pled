#include "file_system.hpp"

#include <cstdint>
#include <cstring>
#include <print>

#include <hardware/flash.h>
#include <hardware/regs/addressmap.h>
#include <lfs.h>
#include <pico/error.h>
#include <pico/flash.h>
#include <pico/platform/panic.h>

#include "constants.hpp"

// Linker-provided symbol marking the end of the firmware.
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" char __flash_binary_end;

namespace {
  bool partition_is_safe() noexcept {
    const auto firmware_end = reinterpret_cast<std::uintptr_t>(&__flash_binary_end);

    return firmware_end <= XIP_BASE + FS_OFFSET;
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
              .block_size     = FS_BLOCK_SIZE,
              .block_count    = FS_BLOCK_COUNT,
              .block_cycles   = 500,
              .cache_size     = FLASH_PAGE_SIZE,
              .lookahead_size = FS_BLOCK_COUNT / 8,

              .read_buffer      = read_buffer_.data(),
              .prog_buffer      = prog_buffer_.data(),
              .lookahead_buffer = lookahead_buffer_.data()},
      fs_{},
      mounted_{false} {}

void FileSystem::init() noexcept {
  std::println("Mounting file system...");

  int result = this->mount();

  if (result == LFS_ERR_CORRUPT) {
    std::println("No filesystem found or file system is corrupted. Formatting...");

    result = this->format();

    if (result != LFS_ERR_OK) {
      panic("Failed to format the file system.");
    }

    result = this->mount();
  }

  if (result != LFS_ERR_OK) {
    panic("Failed to mount the file system after formatting.");
  }

  std::println("File system mounted successfully.");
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

int FileSystem::read(const lfs_config* config, lfs_block_t block, lfs_off_t off, void* buffer, lfs_size_t size) {
  if (!valid_range(block, off, size)) {
    return LFS_ERR_INVAL;
  }

  const std::uint32_t addr = XIP_BASE + flash_offset(block, off);

  std::memcpy(buffer, reinterpret_cast<const void*>(addr), size);

  return LFS_ERR_OK;
}

int FileSystem::prog(const lfs_config* config, lfs_block_t block, lfs_off_t off, const void* buffer, lfs_size_t size) {
  if (!valid_range(block, off, size) || off % FLASH_PAGE_SIZE != 0 || size % FLASH_PAGE_SIZE != 0) {
    return LFS_ERR_INVAL;
  }

  struct Operation {
    std::uint32_t offset;
    const std::uint8_t* data;
    lfs_size_t size;
  };

  Operation operation{.offset = flash_offset(block, off),
                      .data   = static_cast<const std::uint8_t*>(buffer),
                      .size   = size};

  const int result = flash_safe_execute(
      [](void* context) {
        const auto* op = static_cast<Operation*>(context);

        flash_range_program(op->offset, op->data, op->size);
      },
      &operation,
      1000);

  return result == PICO_OK ? LFS_ERR_OK : LFS_ERR_IO;
}

int FileSystem::erase(const lfs_config* config, lfs_block_t block) {
  if (block >= FS_BLOCK_COUNT) {
    return LFS_ERR_INVAL;
  }

  std::uint32_t offset = flash_offset(block);

  const int result = flash_safe_execute(
      [](void* context) {
        const std::uint32_t addr = *static_cast<std::uint32_t*>(context);

        flash_range_erase(addr, FS_BLOCK_SIZE);
      },
      &offset,
      1000);

  return result == PICO_OK ? LFS_ERR_OK : LFS_ERR_IO;
}

int FileSystem::sync(const lfs_config* config) { return LFS_ERR_OK; }
