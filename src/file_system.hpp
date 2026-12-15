#pragma once

#include <array>
#include <cstdint>

#include <hardware/flash.h>
#include <lfs.h>

#include "constants.hpp"

class FileSystem {
public:
  explicit FileSystem();
  ~FileSystem() = default;

  FileSystem(const FileSystem&)            = delete;
  FileSystem& operator=(const FileSystem&) = delete;
  FileSystem(FileSystem&&)                 = delete;
  FileSystem& operator=(FileSystem&&)      = delete;

  constexpr static std::uint32_t flash_offset(lfs_block_t block, lfs_off_t offset = 0) noexcept {
    return FS_OFFSET + (block * FS_BLOCK_SIZE) + offset;
  }

  constexpr static bool valid_range(lfs_block_t block, lfs_off_t offset, lfs_size_t size) noexcept {
    return block < FS_BLOCK_COUNT && offset <= FS_BLOCK_SIZE && size <= FS_BLOCK_SIZE - offset;
  }

  void init() noexcept;
  int mount() noexcept;
  int unmount() noexcept;
  int format() noexcept;

  [[nodiscard]] bool mounted() const noexcept { return this->mounted_; }
  [[nodiscard]] lfs_t* lfs() noexcept { return &this->fs_; }

private:
  std::array<std::uint8_t, FLASH_PAGE_SIZE> read_buffer_;
  std::array<std::uint8_t, FLASH_PAGE_SIZE> prog_buffer_;
  std::array<std::uint8_t, FS_BLOCK_COUNT / 8> lookahead_buffer_;

  const lfs_config config_;
  lfs_t fs_;
  bool mounted_;

  static int read(const lfs_config* config, lfs_block_t block, lfs_off_t off, void* buffer, lfs_size_t size);
  static int prog(const lfs_config* config, lfs_block_t block, lfs_off_t off, const void* buffer, lfs_size_t size);
  static int erase(const lfs_config* config, lfs_block_t block);
  static int sync(const lfs_config* config);
};
