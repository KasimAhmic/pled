#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <gtest/gtest.h>
#include <lfs.h>

#include "../src/application.hpp"
#include "../src/settings.hpp"
#include "configuration.hpp"
#include "output_device.hpp"
#include "record_store.hpp"
#include "schedule.hpp"

namespace {
  class Outputs final : public pled::OutputDevice {
  public:
    [[nodiscard]] pled::Resources resources() const override {
      return {.buses = 1};
    }

    bool idle(std::uint64_t) override {
      return this->ready;
    }

    bool activate(const pled::Configuration& config) override {
      if (config.output_count && config.outputs[0].pins[0] == 7) {
        return false;
      }

      this->pin = config.output_count ? config.outputs[0].pins[0] : 255;

      return true;
    }

    void release(const pled::Configuration&) override {
      ++this->released;
      this->pin = 255;
    }

    void frame(const pled::Configuration&, std::uint64_t, std::uint8_t enabled) override {
      this->mask = enabled;

      if (enabled == 0) {
        ++this->blanks;
      }
    }

    std::uint8_t mask{};
    bool ready{true};
    unsigned pin{255}, blanks{}, released{};
  };

  TEST(Application, GatesOutputsAtTheInstallationWallClock) {
    Outputs outputs;
    Application app(outputs);
    pled::Configuration config{.output_count = 2};
    const auto zone = pled::find_zone("Asia/Kathmandu");
    ASSERT_TRUE(zone);
    config.zone = *zone;

    for (unsigned index = 0; index < 2; ++index) {
      auto& output    = config.outputs[index];
      output.protocol = pled::Protocol::Single;
      output.order    = {};
      output.pins[0]  = static_cast<std::uint8_t>(index);
    }

    config.outputs[0].schedule = {pled::ScheduleMode::Daily, 345, 346};
    config.outputs[1].schedule = {pled::ScheduleMode::Off};
    ASSERT_FALSE(app.apply(config));
    app.update(1);
    app.update(2);
    app.update(20002);
    EXPECT_EQ(outputs.mask, 0);
    constexpr std::uint64_t midnight = 1767225600000000ULL;
    app.update(40002, midnight);
    EXPECT_EQ(outputs.mask, 1);
    app.update(60002, midnight + 60000000);
    EXPECT_EQ(outputs.mask, 0);
    config.global_schedule = {pled::ScheduleMode::On};
    ASSERT_FALSE(app.apply(config));
    app.update(60003);
    app.update(60004);
    app.update(80004);
    EXPECT_EQ(outputs.mask, 3);
  }

  TEST(Application, DoesNotInterruptTransferAndRollsBackFailure) {
    Outputs outputs;
    Application app(outputs);
    pled::Configuration config{.output_count = 1};
    config.outputs[0].pins[0] = 6;
    config.outputs[0].drive   = pled::Drive::Digital;
    ASSERT_FALSE(app.apply(config));
    outputs.ready = false;
    app.update(100);
    EXPECT_EQ(outputs.released, 0u);
    outputs.ready = true;
    app.update(101);
    EXPECT_EQ(outputs.blanks, 1u);
    EXPECT_EQ(outputs.released, 0u);
    app.update(600);
    EXPECT_TRUE(app.last_apply_ok());
    EXPECT_EQ(outputs.blanks, 2u);
    EXPECT_EQ(outputs.pin, 6u);

    config.outputs[0].pins[0] = 23;
    EXPECT_TRUE(app.apply(config));
    EXPECT_EQ(outputs.released, 1u);
    config.outputs[0].pins[0] = 7;
    ASSERT_FALSE(app.apply(config));
    app.update(1000);
    app.update(1600);
    EXPECT_FALSE(app.last_apply_ok());
    EXPECT_FALSE(app.rollback_failed());
    EXPECT_EQ(outputs.pin, 6u);
    outputs.ready = false;
    ASSERT_FALSE(app.apply(config));
    app.update(201600);
    EXPECT_FALSE(app.busy());
    EXPECT_EQ(outputs.pin, 6u);
  }
} // namespace

class TestRecords final : public pled::RecordStorage {
public:
  std::expected<std::size_t, int> read_record(pled::Record record, std::span<char> buffer) override {
    if (record != pled::Record::Led || this->led.size() > buffer.size()) {
      return std::unexpected(LFS_ERR_INVAL);
    }

    std::ranges::copy(this->led, buffer.begin());

    return this->led.size();
  }

  int replace_record(pled::Record record, std::span<const char> bytes) override {
    if (this->fail || record != pled::Record::Led) {
      return LFS_ERR_IO;
    }

    this->led.assign(bytes.begin(), bytes.end());

    return LFS_ERR_OK;
  }

  bool fail{};
  std::string led;
};

TEST(Settings, RestoresOnlyValidatedLedRecordsAndSavesOnlyActiveSnapshot) {
  TestRecords storage;
  Outputs outputs;
  Application app(outputs);
  auto settings = std::make_unique<Settings>(app, storage);
  const std::string initial(settings->active());

  for (const auto* corrupt : {R"({"version":0})", R"({"password":"private-test-value"})", "{"}) {
    storage.led = corrupt;
    settings->restore();
    EXPECT_EQ(settings->active(), initial);
    EXPECT_FALSE(settings->pending());
  }

  constexpr std::string_view data =
      R"({"version":1,"brightness":23,"timeZone":"Australia/Lord_Howe","globalSchedule":{"mode":"daily","onMinute":1200,"offMinute":0},"outputs":[],"regions":[]})";
  ASSERT_FALSE(settings->apply(data));
  EXPECT_FALSE(settings->save());
  app.update(100);
  app.update(700);
  settings->update();
  EXPECT_EQ(settings->active(), data);
  EXPECT_FALSE(settings->saved());
  storage.fail = true;
  EXPECT_FALSE(settings->save());
  EXPECT_EQ(storage.led, "{");
  storage.fail = false;
  EXPECT_TRUE(settings->save());
  EXPECT_EQ(storage.led, data);
  Outputs next_outputs;
  Application next_app(next_outputs);
  auto reboot = std::make_unique<Settings>(next_app, storage);
  reboot->restore();
  next_app.update(100);
  next_app.update(700);
  reboot->update();
  EXPECT_TRUE(reboot->saved());
  EXPECT_EQ(reboot->active(), data);
  EXPECT_EQ(reboot->active().find("password"), std::string_view::npos);
}
