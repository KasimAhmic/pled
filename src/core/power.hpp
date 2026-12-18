#pragma once

#include <array>
#include <optional>

#include "configuration.hpp"

namespace pled {
  enum class SupplyMode { Usb, Shared, Dedicated };
  enum class Rail { Vbus, Regulated, External };

  struct Load {
    Rail rail{};
    unsigned mv{}, unit_ma{}, units_milli{}, channels{};
    bool bare{}, direct{};
    unsigned supply{};
  };

  struct Supply {
    unsigned mv{}, ma{}, path_ma{};
  };

  struct Power {
    SupplyMode mode{};
    unsigned input_mv{}, input_ma{}, path_ma{}, external_mv{}, external_ma{}, external_path_ma{};
    unsigned regulator_ma{}, reserve_ma{}, efficiency{}, margin{};
    std::array<Load, max_outputs> loads{};
    std::array<Supply, 3> additional{};
    unsigned supply_count{};
  };

  [[nodiscard]] std::optional<Error> validate_power(const Configuration& config, const Power& power);
} // namespace pled
