#include <gtest/gtest.h>

#include "configuration.hpp"
#include "power.hpp"

namespace {
  TEST(Power, ChecksSharedInputAndIndependentRailLimits) {
    pled::Configuration config{.output_count = 1};
    config.outputs[0].protocol = pled::Protocol::Sk6812;
    config.outputs[0].count    = 6;
    pled::Power supply{.mode             = pled::SupplyMode::Shared,
                       .input_mv         = 5000,
                       .input_ma         = 1000,
                       .path_ma          = 500,
                       .external_mv      = 5000,
                       .external_ma      = 2000,
                       .external_path_ma = 1500,
                       .regulator_ma     = 250,
                       .reserve_ma       = 150,
                       .efficiency       = 85,
                       .margin           = 20};
    auto& load = supply.loads[0];
    load       = {.rail = pled::Rail::External, .mv = 5000, .unit_ma = 20, .units_milli = 6000, .channels = 4};
    EXPECT_FALSE(pled::validate_power(config, supply));
    supply.input_ma = 700;
    EXPECT_EQ(pled::validate_power(config, supply).value_or(pled::Error{}).code, "power_budget");
    supply.mode = pled::SupplyMode::Dedicated;
    EXPECT_FALSE(pled::validate_power(config, supply));
    supply.supply_count  = 1;
    supply.additional[0] = {.mv = 5000, .ma = 1000, .path_ma = 500};
    load.supply          = 1;
    EXPECT_EQ(pled::validate_power(config, supply).value_or(pled::Error{}).code, "power_budget");
    supply.additional[0].path_ma = 1000;
    EXPECT_FALSE(pled::validate_power(config, supply));
    load.supply = 2;
    EXPECT_EQ(pled::validate_power(config, supply).value_or(pled::Error{}).code, "rail_unavailable");
    load.supply = 0;
    load.mv     = 12000;
    EXPECT_EQ(pled::validate_power(config, supply).value_or(pled::Error{}).code, "voltage_mismatch");
    load.mv     = 5000;
    load.direct = true;
    EXPECT_EQ(pled::validate_power(config, supply).value_or(pled::Error{}).code, "load_limits");
  }
} // namespace
