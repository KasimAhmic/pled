#include "power.hpp"

#include <algorithm>
#include <array>
#include <optional>

#include "configuration.hpp"

namespace pled {
  std::optional<Error> validate_power(const Configuration& config, const Power& power) {
    if (config.output_count > max_outputs || power.input_mv > 5500 ||
        power.input_mv < (power.mode == SupplyMode::Shared ? 1800u : 4500u) || !power.input_ma ||
        power.input_ma > 50000 || !power.path_ma || power.path_ma > 50000 || !power.external_mv ||
        power.external_mv > 48000 || !power.external_ma || power.external_ma > 50000 || !power.external_path_ma ||
        power.external_path_ma > 50000 || !power.regulator_ma || power.regulator_ma >= 300 || power.reserve_ma < 100 ||
        power.reserve_ma > 1000 || power.efficiency < 50 || power.efficiency > 100 || power.margin < 10 ||
        power.margin > 90) {
      return Error{"supply_limits"};
    }

    if (power.mode != SupplyMode::Usb && power.mode != SupplyMode::Shared && power.mode != SupplyMode::Dedicated) {
      return Error{"supply_limits"};
    }

    if (power.supply_count > power.additional.size() || (power.supply_count && power.mode != SupplyMode::Dedicated)) {
      return Error{"supply_limits"};
    }

    std::array<double, 3> separate{};

    for (unsigned supply_index = 0; supply_index < power.supply_count; ++supply_index) {
      const auto& rail = power.additional[supply_index];

      if (!rail.mv || rail.mv > 48000 || !rail.ma || rail.ma > 50000 || !rail.path_ma || rail.path_ma > 50000) {
        return Error{"supply_limits", supply_index};
      }
    }

    double regulated = 0, external = 0, vbus = 0, gpio = 0;

    for (unsigned output_index = 0; output_index < config.output_count; ++output_index) {
      const auto& output = config.outputs[output_index];
      const auto type    = geometry(output.protocol);
      const auto& load   = power.loads[output_index];

      if (!type || !load.mv || load.mv > 48000 || !load.unit_ma || load.unit_ma > 50000 || !load.units_milli ||
          load.units_milli > 1000000 || !load.channels || load.channels > 4 ||
          (type->addressable && load.units_milli != output.count * 1000u) ||
          (load.direct &&
           (type->addressable || !load.bare || load.rail != Rail::Regulated || load.channels != type->channels))) {
        return Error{"load_limits", output_index};
      }

      if (load.supply > power.supply_count || (load.supply && load.rail != Rail::External)) {
        return Error{"rail_unavailable", output_index};
      }

      const double current = static_cast<double>(load.unit_ma) * load.units_milli / 1000.0 * load.channels *
                             output.copies;
      unsigned mv{};

      switch (load.rail) {
      case Rail::Vbus: {
        if (power.mode == SupplyMode::Shared) {
          return Error{"rail_unavailable", output_index};
        }

        mv = power.input_mv;
        vbus += current;
        break;
      }

      case Rail::Regulated: {
        mv = 3300;
        regulated += current;
        break;
      }

      case Rail::External: {
        if (power.mode == SupplyMode::Usb) {
          return Error{"rail_unavailable", output_index};
        }

        if (load.supply) {
          mv = power.additional[load.supply - 1].mv;
          separate[load.supply - 1] += current;
        } else {
          mv = power.mode == SupplyMode::Shared ? power.input_mv : power.external_mv;
          external += current;
        }

        break;
      }

      default: {
        return Error{"rail_unavailable", output_index};
      }
      }

      if (load.bare ? load.mv >= mv : load.mv != mv) {
        return Error{"voltage_mismatch", output_index};
      }

      if (load.direct) {
        if (current / load.channels > 4.0) {
          return Error{"gpio_current", output_index};
        }

        gpio += current;
      }
    }

    const double usable = (100.0 - power.margin) / 100.0;

    for (unsigned supply_index = 0; supply_index < power.supply_count; ++supply_index) {
      if (separate[supply_index] >
          std::min(power.additional[supply_index].ma, power.additional[supply_index].path_ma) * usable) {
        return Error{"power_budget", supply_index};
      }
    }

    const double upstream = power.reserve_ma + vbus +
                            regulated * 3300.0 / (power.input_mv * (power.efficiency / 100.0));
    const double shared   = power.mode == SupplyMode::Shared ? external : 0;

    if (gpio > 32 || regulated > power.regulator_ma * usable || upstream > power.path_ma * usable ||
        upstream + shared > power.input_ma * usable || external > power.external_path_ma * usable ||
        (power.mode == SupplyMode::Dedicated && external > power.external_ma * usable) ||
        (power.mode != SupplyMode::Shared && upstream > 500 * usable)) {
      return Error{"power_budget"};
    }

    return std::nullopt;
  }
} // namespace pled
