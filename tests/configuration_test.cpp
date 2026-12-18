#include <array>
#include <cstdint>
#include <span>

#include <gtest/gtest.h>

#include "color.hpp"
#include "configuration.hpp"

namespace {
  using namespace pled;

  TEST(Configuration, MapsOnlyExposedGpioAndRejectsPwmAliases) {
    EXPECT_EQ(header_pin(6), 9u);
    EXPECT_EQ(header_pin(28), 34u);
    EXPECT_FALSE(header_pin(23));
    EXPECT_FALSE(header_pin(255));
    Configuration config{.output_count = 2};
    auto& first       = config.outputs[0];
    first.protocol    = Protocol::Single;
    first.order       = {};
    first.pins[0]     = 0;
    config.outputs[1] = first;
    auto& second      = config.outputs[1];
    EXPECT_EQ(validate(config, {}).value_or(Error{}).code, "pin_conflict");
    second.pins[0] = 16;
    EXPECT_EQ(validate(config, {}).value_or(Error{}).code, "pwm_conflict");
    second.drive = Drive::Digital;
    EXPECT_FALSE(validate(config, {}));
    EXPECT_EQ(validate(config, {.reserved_gpio = 1}).value_or(Error{}).code, "pin_conflict");
  }

  TEST(Configuration, SegmentsAndPixelOverridesHaveStablePrecedence) {
    Configuration config{.output_count = 1, .region_count = 2};
    auto& output            = config.outputs[0];
    output.count            = max_pixels;
    output.copies           = 2;
    output.drive            = Drive::Digital;
    output.pins[0]          = 6;
    output.effect.color.red = 255;
    config.regions[0] = {.output = 0, .first = 2, .count = 1, .individual = true, .effect = {.color = {0, 255, 0}}};
    config.regions[1] = {.output = 0, .first = 1, .count = 4, .effect = {.color = {0, 0, 255}}};
    EXPECT_FALSE(validate(config, {.buses = 1}));
    EXPECT_EQ(render_pixel(config, 0, 2, 0), (Color{0, 255, 0}));
    EXPECT_EQ(render_pixel(config, 0, 4, 0), (Color{0, 0, 255}));
    EXPECT_EQ(render_pixel(config, 0, 5, 0), (Color{255, 0, 0}));
    EXPECT_EQ(validate(config, {}).value_or(Error{}).code, "bus_limit");
    config.regions[0].individual = false;
    EXPECT_EQ(validate(config, {.buses = 1}).value_or(Error{}).code, "overlap");
    config.regions[1].first = max_pixels;
    EXPECT_EQ(validate(config, {.buses = 1}).value_or(Error{}).code, "region_range");
  }

  TEST(Configuration, EncodesChipsetSpecificChannelOrder) {
    Output output;
    constexpr Color color{1, 2, 3, 4};
    EXPECT_EQ(encode_pixel(output, color), 0x02010300u);
    output.protocol = Protocol::Sk6812;
    output.order[3] = 'W';
    EXPECT_EQ(encode_pixel(output, color), 0x02010304u);
    output.protocol = Protocol::Apa102;
    EXPECT_FALSE(encode_pixel(output, color));
    output.order = {'B', 'G', 'R', 0};
    EXPECT_EQ(encode_pixel(output, color), 0xff030201u);
    output.order[2] = 'B';
    EXPECT_FALSE(encode_pixel(output, color));
  }
} // namespace

TEST(Configuration, EncodesCompleteFramesThroughTheMaximumDaisyChain) {
  pled::Configuration config{.output_count = 1};
  auto& output        = config.outputs[0];
  output.protocol     = pled::Protocol::Apa102;
  output.count        = pled::max_pixels;
  output.order        = {'B', 'G', 'R', 0};
  output.effect.color = {1, 2, 3, 0};
  std::array<std::uint32_t, 131> frame{};
  ASSERT_EQ(pled::encode_frame(config, 0, 0, false, frame), frame.size());
  EXPECT_EQ(frame.front(), 0u);
  EXPECT_EQ(frame[1], 0xff030201u);
  EXPECT_EQ(frame[128], 0xff030201u);
  EXPECT_EQ(frame[129], 0xffffffffu);
  EXPECT_EQ(frame[130], 0xffffffffu);
  EXPECT_FALSE(pled::encode_frame(config, 0, 0, true, std::span(frame).first(130)));
  ASSERT_EQ(pled::encode_frame(config, 0, 0, true, frame), frame.size());
  EXPECT_EQ(frame[1], 0xff000000u);
  output.protocol           = pled::Protocol::Sk6812;
  output.order              = {'G', 'R', 'B', 'W'};
  output.effect.color.white = 4;
  ASSERT_EQ(pled::encode_frame(config, 0, 0, false, frame), 128u);
  EXPECT_EQ(frame[127], 0x02010304u);
  output.count = 0;
  EXPECT_FALSE(pled::encode_frame(config, 0, 0, false, frame));
}
