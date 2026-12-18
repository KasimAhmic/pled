#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

#include <hardware/flash.h>
#include <lfs.h>

#include "flash_geometry.hpp"
#include "record_store.hpp"

class FileSystem final : public pled::RecordStorage {
public:
  explicit FileSystem();
  ~FileSystem() override;

  FileSystem(const FileSystem&)            = delete;
  FileSystem& operator=(const FileSystem&) = delete;
  FileSystem(FileSystem&&)                 = delete;
  FileSystem& operator=(FileSystem&&)      = delete;

  [[nodiscard]] int mount() noexcept;
  [[nodiscard]] int unmount() noexcept;
  [[nodiscard]] int format() noexcept;

  [[nodiscard]] bool mounted() const noexcept {
    return this->mounted_;
  }

  [[nodiscard]] std::expected<std::size_t, int> read_record(pled::Record record, std::span<char> bytes) override;
  [[nodiscard]] int replace_record(pled::Record record, std::span<const char> bytes) override;

private:
  std::array<std::uint8_t, FLASH_PAGE_SIZE> read_buffer_;
  std::array<std::uint8_t, FLASH_PAGE_SIZE> prog_buffer_;
  std::array<std::uint8_t, pled::flash::lookahead_bytes> lookahead_buffer_;

  const lfs_config config_;
  lfs_t fs_;
  bool mounted_;

  static int read(const lfs_config* config, lfs_block_t block, lfs_off_t off, void* buffer, lfs_size_t size);
  static int prog(const lfs_config* config, lfs_block_t block, lfs_off_t off, const void* buffer, lfs_size_t size);
  static int erase(const lfs_config* config, lfs_block_t block);
  static int sync(const lfs_config* config);
};
