#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

#include <gtest/gtest.h>

#include "schedule.hpp"

namespace {
  void expect_minute(std::string_view name,
                     int year,
                     unsigned month,
                     unsigned day,
                     unsigned hour,
                     unsigned minute,
                     unsigned expected) {
    using namespace std::chrono;
    const auto id = pled::find_zone(name);
    ASSERT_TRUE(id);
    const sys_days date = std::chrono::year{year} / month / day;
    const auto stamp = duration_cast<microseconds>((date + hours{hour} + minutes{minute}).time_since_epoch()).count();
    EXPECT_EQ(pled::local_minute(*id, static_cast<std::uint64_t>(stamp)), expected) << name;
  }

  TEST(Schedule, WorldwideClockTransitionsAndCalendar) {
    expect_minute("America/New_York", 2026, 3, 8, 6, 59, 119);
    expect_minute("America/New_York", 2026, 3, 8, 7, 0, 180);
    expect_minute("America/New_York", 2026, 11, 1, 5, 30, 90);
    expect_minute("America/New_York", 2026, 11, 1, 6, 30, 90);
    expect_minute("Australia/Lord_Howe", 2026, 10, 3, 15, 30, 150);
    expect_minute("Asia/Kathmandu", 2028, 2, 29, 18, 15, 0);
    expect_minute("US/Eastern", 2500, 7, 1, 0, 0, 1200);
    expect_minute("Pacific/Apia", 2011, 12, 30, 10, 0, 0);
    EXPECT_FALSE(pled::find_zone("invented/timezone"));
    EXPECT_FALSE(pled::local_minute(65535, 0));
    EXPECT_FALSE(pled::local_minute(0, std::nullopt));
  }

  TEST(Schedule, GlobalOverridesAndHalfOpenWindows) {
    using enum pled::ScheduleMode;
    const pled::Schedule follow{Device}, night{Daily, 1200, 0}, day{Daily, 0, 1200};
    EXPECT_TRUE(pled::output_enabled(night, day, 1200));
    EXPECT_FALSE(pled::output_enabled(night, day, 0));
    EXPECT_FALSE(pled::output_enabled(follow, night, 1199));
    EXPECT_TRUE(pled::output_enabled(follow, day, 1199));
    EXPECT_FALSE(pled::output_enabled(follow, day, std::nullopt));
    EXPECT_TRUE(pled::output_enabled({On}, {Off}, std::nullopt));
    EXPECT_FALSE(pled::output_enabled({Off}, {On}, 600));
    EXPECT_FALSE(pled::valid_schedule(follow, false));
    EXPECT_FALSE(pled::valid_schedule({Daily, 60, 60}, true));
    EXPECT_FALSE(pled::valid_schedule({Daily, 1440, 0}, true));
  }
} // namespace
