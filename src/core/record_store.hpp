#pragma once

#include <cstddef>
#include <expected>
#include <span>

#include <lfs.h>

namespace pled {
  enum class Record { Led, WiFi };

  class RecordStorage {
  public:
    virtual ~RecordStorage() = default;
    [[nodiscard]] virtual std::expected<std::size_t, int> read_record(Record record, std::span<char> destination) = 0;
    [[nodiscard]] virtual int replace_record(Record record, std::span<const char> data)                           = 0;
  };

  // The caller owns the mounted volume and serializes all access on the main loop.
  class RecordStore {
  public:
    explicit RecordStore(lfs_t& volume)
        : volume_(volume) {}

    [[nodiscard]] std::expected<std::size_t, int> read(Record record, std::span<char> destination) const;
    [[nodiscard]] int replace(Record record, std::span<const char> data) const;

    static constexpr std::size_t max_led_bytes  = 16 * 1024;
    static constexpr std::size_t max_wifi_bytes = 512;

  private:
    lfs_t& volume_;
  };
} // namespace pled
