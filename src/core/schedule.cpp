#include "schedule.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>

namespace {
  struct Zone {
    std::string_view name;
    std::uint16_t first;
    std::uint16_t count;
    std::uint16_t tail;
  };

#include "zone_tables.inc"

  std::int32_t zone_offset(const Zone& zone, std::uint64_t seconds) {
    const auto history = std::span(starts).subspan(zone.first, zone.count);

    if (seconds <= history.back()) {
      const auto next = std::ranges::upper_bound(history, seconds);

      return offsets[zone.first + (next - history.begin()) - 1];
    }

    const auto& rule    = tails[zone.tail];
    const auto standard = rule[0];
    const auto daylight = rule[1];

    if (standard == daylight) {
      return standard;
    }

    using namespace std::chrono;
    // Gregorian dates and weekdays recur every 400 years. Reduction also keeps
    // even the largest microsecond timestamp inside chrono::year's range.
    const sys_days date{days{static_cast<int>((seconds / 86400) % 146097)}};
    const auto year        = year_month_day{date}.year();
    const sys_days january = year / January / 1;
    const auto shape       = weekday{january}.c_encoding() + (year.is_leap() ? 7u : 0u);
    const auto elapsed     = (date - january).count() * 86400LL + static_cast<int>(seconds % 86400);
    const auto begin       = rule[2 + shape * 2];
    const auto end         = rule[3 + shape * 2];
    const bool summer      = begin < end ? begin <= elapsed && elapsed < end : elapsed >= begin || elapsed < end;

    return summer ? daylight : standard;
  }
} // namespace

namespace pled {
  std::optional<ZoneId> find_zone(std::string_view name) {
    const auto found = std::ranges::lower_bound(zones, name, {}, &Zone::name);

    if (found == std::end(zones) || found->name != name) {
      return std::nullopt;
    }

    return static_cast<ZoneId>(found - std::begin(zones) + 1);
  }

  bool valid_zone(ZoneId zone) {
    return zone <= std::size(zones);
  }

  std::optional<unsigned> local_minute(ZoneId zone, std::optional<std::uint64_t> unix_time_us) {
    if (!unix_time_us || !valid_zone(zone)) {
      return std::nullopt;
    }

    const auto seconds = *unix_time_us / 1000000;
    const auto offset  = zone == 0 ? 0 : zone_offset(zones[zone - 1], seconds);
    const auto local   = static_cast<int>(seconds % 86400) + offset;

    return static_cast<unsigned>((local % 86400 + 86400) % 86400) / 60;
  }

  bool valid_schedule(const Schedule& schedule, bool global) {
    if (schedule.mode == ScheduleMode::Daily) {
      return schedule.on_minute < 1440 && schedule.off_minute < 1440 && schedule.on_minute != schedule.off_minute;
    }

    return (schedule.mode == ScheduleMode::On || schedule.mode == ScheduleMode::Off ||
            (global && schedule.mode == ScheduleMode::Device)) &&
           schedule.on_minute == 0 && schedule.off_minute == 0;
  }

  bool output_enabled(const Schedule& global, const Schedule& device, std::optional<unsigned> minute) {
    const auto& policy = global.mode == ScheduleMode::Device ? device : global;

    if (policy.mode != ScheduleMode::Daily || !minute) {
      return policy.mode == ScheduleMode::On;
    }

    return policy.on_minute < policy.off_minute ? policy.on_minute <= *minute && *minute < policy.off_minute
                                                : *minute >= policy.on_minute || *minute < policy.off_minute;
  }
} // namespace pled
