#include <cstdint>
#include <limits>

#include <gtest/gtest.h>

#include "animation.hpp"
#include "color.hpp"

namespace {
  using namespace pled;

  TEST(Animation, BrightnessAndContinuousPeriodBoundaries) {
    Effect effect{.kind = EffectKind::Blink, .color = {255, 0, 0, 255}, .period_ms = 100, .brightness = 128};
    EXPECT_EQ(render(effect, 49, 0, 1, 128), (Color{64, 0, 0, 64}));
    EXPECT_EQ(render(effect, 50, 0, 1, 255), Color{});
    EXPECT_EQ(render(effect, 100, 0, 1, 255), (Color{128, 0, 0, 128}));
    EXPECT_EQ(render(effect, 200, 0, 1, 255), (Color{128, 0, 0, 128}));
    effect.period_ms = 0;
    EXPECT_FALSE(valid(effect));
    EXPECT_EQ(render(effect, 0, 0, 1, 255), Color{});
  }

  TEST(Animation, InterpolatesFadeRainbowAndKeyframes) {
    Effect effect{.kind = EffectKind::Fade, .target = {0, 0, 0, 200}, .period_ms = 120};
    EXPECT_EQ(render(effect, 30, 0, 1, 255), (Color{0, 0, 0, 100}));
    effect.kind = EffectKind::Rainbow;
    EXPECT_EQ(render(effect, 40, 0, 1, 255), (Color{0, 255, 0}));
    effect.kind = EffectKind::Sequence;
    EXPECT_FALSE(valid(effect));
    effect.step_count = 2;
    effect.steps[1]   = {100, 0, 0};
    EXPECT_EQ(render(effect, 30, 0, 1, 255), (Color{50, 0, 0}));
  }

  TEST(Animation, ChaseUsesBoundedIndicesAtExtremeTime) {
    Effect effect{.kind = EffectKind::Chase, .color = {255, 255, 255}, .period_ms = 4};
    EXPECT_EQ(render(effect, 1, 0, 4, 255), (Color{128, 128, 128}));
    EXPECT_EQ(render(effect, 1, 1, 4, 255), effect.color);
    EXPECT_EQ(render(effect, std::numeric_limits<std::uint64_t>::max(), 0, 1, 255), effect.color);
    EXPECT_EQ(render(effect, 1, 4, 4, 255), Color{});
    effect.kind = static_cast<EffectKind>(99);
    EXPECT_FALSE(valid(effect));
  }
} // namespace
