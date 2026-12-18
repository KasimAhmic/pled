#include "record_store.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include <lfs.h>

namespace {
  struct Paths {
    const char* active;
    const char* pending;
    std::size_t limit;
  };

  std::optional<Paths> paths_for(pled::Record record) {
    switch (record) {
    case pled::Record::Led: {
      return Paths{"led.json", "led.tmp", pled::RecordStore::max_led_bytes};
    }

    case pled::Record::WiFi: {
      return Paths{"wifi.json", "wifi.tmp", pled::RecordStore::max_wifi_bytes};
    }
    }

    return std::nullopt;
  }

  class File {
  public:
    explicit File(lfs_t& volume)
        : volume_(volume) {}

    ~File() {
      (void)this->close();

      for (auto& byte : this->cache_) {
        volatile std::uint8_t& destination = byte;
        destination                        = 0;
      }
    }

    File(const File&)            = delete;
    File& operator=(const File&) = delete;

    [[nodiscard]] int open(const char* path, int flags) {
      if (this->volume_.cfg->cache_size > this->cache_.size()) {
        return LFS_ERR_INVAL;
      }

      const int result = lfs_file_opencfg(&this->volume_, &this->handle, path, flags, &this->config_);
      this->open_      = result == 0;

      return result;
    }

    [[nodiscard]] int close() {
      if (!this->open_) {
        return LFS_ERR_OK;
      }

      this->open_ = false;

      return lfs_file_close(&this->volume_, &this->handle);
    }

    lfs_file_t handle{};

  private:
    lfs_t& volume_;
    std::array<std::uint8_t, 256> cache_{};
    lfs_file_config config_{.buffer = this->cache_.data()};
    bool open_{};
  };
} // namespace

namespace pled {
  std::expected<std::size_t, int> RecordStore::read(Record record, std::span<char> destination) const {
    const auto paths = paths_for(record);

    if (!paths) {
      return std::unexpected(LFS_ERR_INVAL);
    }

    File file{this->volume_};

    if (const int result = file.open(paths->active, LFS_O_RDONLY); result < 0) {
      return std::unexpected(result);
    }

    const auto size = lfs_file_size(&this->volume_, &file.handle);

    if (size < 0) {
      return std::unexpected(size);
    }

    const auto count = static_cast<lfs_size_t>(size);

    if (count == 0 || count > destination.size() || count > paths->limit) {
      return std::unexpected(LFS_ERR_INVAL);
    }

    const auto received = lfs_file_read(&this->volume_, &file.handle, destination.data(), count);

    if (received != size) {
      return std::unexpected(received < 0 ? received : static_cast<int>(LFS_ERR_IO));
    }

    if (const int result = file.close(); result < 0) {
      return std::unexpected(result);
    }

    return count;
  }

  int RecordStore::replace(Record record, std::span<const char> data) const {
    const auto paths = paths_for(record);

    if (!paths || data.empty() || data.size() > paths->limit) {
      return LFS_ERR_INVAL;
    }

    File file{this->volume_};

    if (const int result = file.open(paths->pending, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC); result < 0) {
      return result;
    }

    const auto size    = static_cast<lfs_size_t>(data.size());
    const auto written = lfs_file_write(&this->volume_, &file.handle, data.data(), size);

    if (written < 0) {
      return written;
    }

    if (static_cast<lfs_size_t>(written) != size) {
      return LFS_ERR_IO;
    }

    if (const int result = lfs_file_sync(&this->volume_, &file.handle); result < 0) {
      return result;
    }

    if (const int result = file.close(); result < 0) {
      return result;
    }

    return lfs_rename(&this->volume_, paths->pending, paths->active);
  }
} // namespace pled
