#include <cstddef>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "animation.hpp"
#include "color.hpp"
#include "config_parser.hpp"
#include "configuration.hpp"
#include "schedule.hpp"

namespace {
  TEST(ConfigParser, AcceptsVersionedConfigurationAndRejectsMalformedCorpus) {
    pled::ConfigParser parser;
    pled::Configuration staging{};
    const pled::Resources resources{.buses = 1};
    constexpr std::string_view valid =
        R"({"version":1,"brightness":255,"outputs":[{"protocol":"apa102","drive":"digital","order":"BGR","pins":[6,7],"count":8,"copies":1,"activeLow":false,"effect":{"kind":"static","color":[1,2,3,0]}}],"regions":[]})";
    ASSERT_FALSE(parser.parse(valid, resources, staging));
    EXPECT_EQ(staging.outputs[0].protocol, pled::Protocol::Apa102);
    const auto mutate = [&](std::string_view from, std::string_view to) {
      std::string input(valid);
      input.replace(input.find(from), from.size(), to);
      EXPECT_TRUE(parser.parse(input, resources, staging)) << input;
    };

    mutate("\"version\":1", R"("version":1,"version":1)");
    mutate("\"version\":1", R"("version":1,"timeZone":"Mars/Olympus")");
    mutate("\"version\":1", R"("version":1,"globalSchedule":{"mode":"off","onMinute":0})");
    mutate("\"protocol\"", R"("schedule":{"mode":"device"},"protocol")");
    mutate("\"protocol\"", R"("schedule":{"mode":"daily","onMinute":80,"offMinute":80},"protocol")");
    mutate("255", "256");
    mutate("\"count\":8", "\"count\":18446744073709551615");
    mutate("[6,7]", "[6,6]");
    mutate("false", "0");
    mutate("apa102", "other");
    mutate("BGR", "BGRW");
    mutate("\"kind\"", "\"unknown\"");
    mutate("1,2,3,0", "1,2,3,0,1");
    mutate("\"regions\":[]", "\"regions\":[[[[[[[[[[]]]]]]]]]]");

    for (std::size_t end = 0; end < valid.size(); ++end) {
      EXPECT_TRUE(parser.parse(valid.substr(0, end), resources, staging));
    }

    EXPECT_TRUE(parser.parse(std::string(pled::ConfigParser::max_bytes + 1, ' '), resources, staging));
    EXPECT_FALSE(parser.parse(valid, resources, staging));
  }
} // namespace

TEST(ConfigParser, AppliesSharedScheduledFixtureAndResetsDefaultsForOlderRecords) {
  std::ifstream fixture(PLED_FIXTURE_DIR "/scheduled.json", std::ios::binary);
  ASSERT_TRUE(fixture);
  const std::string json(std::istreambuf_iterator<char>(fixture), {});
  pled::ConfigParser parser;
  pled::Configuration config;
  ASSERT_FALSE(parser.parse(json, {}, config));
  EXPECT_EQ(config.zone, pled::find_zone("America/New_York"));
  EXPECT_EQ(config.global_schedule.mode, pled::ScheduleMode::Device);
  EXPECT_EQ(config.outputs[0].schedule.mode, pled::ScheduleMode::Daily);
  EXPECT_EQ(config.outputs[0].schedule.on_minute, 1200);
  EXPECT_EQ(config.outputs[0].schedule.off_minute, 0);
  ASSERT_FALSE(parser.parse(R"({"version":1,"brightness":255,"outputs":[],"regions":[]})", {}, config));
  EXPECT_EQ(config.zone, 0);
  EXPECT_EQ(config.global_schedule.mode, pled::ScheduleMode::Device);
}

TEST(ConfigParser, MigratesSavedLegacyChase) {
  std::ifstream fixture(PLED_FIXTURE_DIR "/legacy.json", std::ios::binary);
  ASSERT_TRUE(fixture);
  const std::string json(std::istreambuf_iterator<char>(fixture), {});
  pled::ConfigParser parser;
  pled::Configuration config;
  ASSERT_FALSE(parser.parse(json, {.buses = 1}, config));
  EXPECT_EQ(config.outputs[0].effect.kind, pled::EffectKind::Chase);
  EXPECT_EQ(pled::render(config.outputs[0].effect, 0, 0, 6, 255), (pled::Color{16, 0, 0}));
}

TEST(ConfigParser, OlderFiniteEffectsNowLoopContinuously) {
  pled::ConfigParser parser;
  pled::Configuration config;
  constexpr std::string_view json =
      R"({"version":1,"brightness":255,"outputs":[{"protocol":"ws2812","drive":"digital","order":"RGB","pins":[6],"count":1,"copies":1,"activeLow":false,"effect":{"kind":"blink","color":[32,0,0,0],"period":100,"duration":50,"repeats":1}}],"regions":[]})";
  ASSERT_FALSE(parser.parse(json, {.buses = 1}, config));
  EXPECT_EQ(pled::render(config.outputs[0].effect, 200, 0, 1, 255), (pled::Color{32, 0, 0}));
}
