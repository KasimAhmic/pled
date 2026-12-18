#include "flash_geometry.hpp"

#include <cstdint>
#include <limits>

#include <gtest/gtest.h>

namespace {
  using namespace pled::flash;

  TEST(FlashGeometry, CoversExactlyTheLast205Sectors) {
    EXPECT_EQ(sector_count, 205u);
    EXPECT_EQ(address(0, 0, sector_size), 0x333000u);
    EXPECT_EQ(address(204, sector_size - 1, 1), 0x3fffffu);
    EXPECT_FALSE(address(205, 0, 1));
    EXPECT_FALSE(address(204, sector_size - 1, 2));
  }

  TEST(FlashGeometry, RejectsInvalidRangesBeforeArithmetic) {
    constexpr auto maximum = std::numeric_limits<std::uint32_t>::max();
    EXPECT_FALSE(address(maximum, 0, 1));
    EXPECT_FALSE(address(0, maximum, 1));
    EXPECT_FALSE(address(0, 1, maximum));
    EXPECT_FALSE(address(0, 0, 0));
    EXPECT_FALSE(address(0, sector_size, 1));
  }

  TEST(FlashGeometry, ProgramRequiresCompleteAlignedPages) {
    EXPECT_FALSE(program_address(0, 1, page_size));
    EXPECT_FALSE(program_address(0, 0, page_size - 1));
    EXPECT_FALSE(program_address(0, sector_size - page_size, 2 * page_size));
    EXPECT_EQ(program_address(204, sector_size - page_size, page_size), capacity - page_size);
  }
} // namespace
