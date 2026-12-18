#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace pled {
  enum class ScheduleMode { Device, On, Off, Daily };

  struct Schedule {
    ScheduleMode mode{ScheduleMode::On};
    std::uint16_t on_minute{};
    std::uint16_t off_minute{};
  };

  // Zero denotes UTC for configurations that predate scheduling.
  using ZoneId = std::uint16_t;

  [[nodiscard]] std::optional<ZoneId> find_zone(std::string_view name);
  [[nodiscard]] bool valid_zone(ZoneId zone);
  [[nodiscard]] std::optional<unsigned> local_minute(ZoneId zone, std::optional<std::uint64_t> unix_time_us);
  [[nodiscard]] bool valid_schedule(const Schedule& schedule, bool global);
  [[nodiscard]] bool output_enabled(const Schedule& global, const Schedule& device, std::optional<unsigned> minute);
} // namespace pled
