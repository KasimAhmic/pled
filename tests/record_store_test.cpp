#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>
#include <lfs.h>

#include "record_store.hpp"

namespace {
  class Volume {
  public:
    Volume()
        : bytes(32 * 4096, 0xff) {
      this->config.context = this;
      this->config.read = [](const lfs_config* cfg, lfs_block_t block, lfs_off_t offset, void* out, lfs_size_t size) {
        auto& self = *static_cast<Volume*>(cfg->context);

        if (!self.valid(block, offset, size)) {
          return static_cast<int>(LFS_ERR_INVAL);
        }

        std::memcpy(out, self.bytes.data() + block * 4096 + offset, size);

        return 0;
      };

      this->config.prog =
          [](const lfs_config* cfg, lfs_block_t block, lfs_off_t offset, const void* in, lfs_size_t size) {
            auto& self = *static_cast<Volume*>(cfg->context);

            if (!self.valid(block, offset, size) || self.cut()) {
              return static_cast<int>(LFS_ERR_IO);
            }

            std::memcpy(self.bytes.data() + block * 4096 + offset, in, size);

            return 0;
          };

      this->config.erase = [](const lfs_config* cfg, lfs_block_t block) {
        auto& self = *static_cast<Volume*>(cfg->context);

        if (!self.valid(block, 0, 4096) || self.cut()) {
          return static_cast<int>(LFS_ERR_IO);
        }

        std::fill_n(self.bytes.data() + block * 4096, 4096, 0xff);

        return 0;
      };

      this->config.sync           = [](const lfs_config*) { return 0; };
      this->config.read_size      = 1;
      this->config.prog_size      = 256;
      this->config.block_size     = 4096;
      this->config.block_count    = 32;
      this->config.block_cycles   = 500;
      this->config.cache_size     = 256;
      this->config.lookahead_size = 8;
    }

    ~Volume() {
      if (this->mounted) {
        (void)lfs_unmount(&this->fs);
      }
    }

    Volume(const Volume&)            = delete;
    Volume& operator=(const Volume&) = delete;

    int mount() {
      const int result = lfs_mount(&this->fs, &this->config);
      this->mounted    = result == 0;

      return result;
    }

    [[nodiscard]] bool valid(lfs_block_t block, lfs_off_t offset, lfs_size_t size) const {
      return block < this->config.block_count && offset <= 4096 && size <= 4096 - offset;
    }

    bool cut() {
      if (!this->writes_left) {
        return false;
      }

      if (*this->writes_left == 0) {
        return true;
      }

      --*this->writes_left;

      return false;
    }

    lfs_config config{};
    lfs_t fs{};
    std::vector<std::uint8_t> bytes;
    std::optional<unsigned> writes_left;
    bool mounted{};
  };

  TEST(RecordStore, InterruptedReplacementRemountsWithCompleteRecord) {
    Volume initial;
    ASSERT_EQ(lfs_format(&initial.fs, &initial.config), 0);
    ASSERT_EQ(initial.mount(), 0);
    constexpr std::string_view previous = "previous";
    constexpr std::string_view wifi     = "separate";
    pled::RecordStore store(initial.fs);
    ASSERT_EQ(store.replace(pled::Record::Led, previous), 0);
    ASSERT_EQ(store.replace(pled::Record::WiFi, wifi), 0);
    const std::string next(1000, 'x');

    for (unsigned limit = 0; limit < 64; ++limit) {
      SCOPED_TRACE(limit);
      Volume interrupted;
      interrupted.bytes = initial.bytes;
      ASSERT_EQ(interrupted.mount(), 0);
      interrupted.writes_left = limit;
      const auto result       = pled::RecordStore(interrupted.fs).replace(pled::Record::Led, next);

      Volume restarted;
      restarted.bytes = interrupted.bytes;
      ASSERT_EQ(restarted.mount(), 0);
      pled::RecordStore restored(restarted.fs);
      std::array<char, 1000> buffer{};
      const auto size = restored.read(pled::Record::Led, buffer);
      ASSERT_TRUE(size.has_value());
      EXPECT_EQ(std::string_view(buffer.data(), *size), result == 0 ? next : previous);
      const auto wifi_size = restored.read(pled::Record::WiFi, buffer);
      ASSERT_TRUE(wifi_size.has_value());
      EXPECT_EQ(std::string_view(buffer.data(), *wifi_size), wifi);

      if (result == 0) {
        EXPECT_GT(limit, 0u);

        return;
      }
    }

    FAIL() << "Replacement failed even with all flash operations available";
  }

  TEST(RecordStore, RejectsTooLargeAndEmptyRecords) {
    Volume volume;
    ASSERT_EQ(lfs_format(&volume.fs, &volume.config), 0);
    ASSERT_EQ(volume.mount(), 0);
    pled::RecordStore store(volume.fs);
    const std::string oversized(pled::RecordStore::max_wifi_bytes + 1, 'x');
    EXPECT_EQ(store.replace(pled::Record::WiFi, oversized), LFS_ERR_INVAL);
    EXPECT_EQ(store.replace(pled::Record::WiFi, {}), LFS_ERR_INVAL);
    EXPECT_EQ(store.replace(pled::Record::WiFi, std::string_view("good")), 0);
    std::array<char, 3> short_buffer{};
    const auto result = store.read(pled::Record::WiFi, short_buffer);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(), LFS_ERR_INVAL);
  }
} // namespace
