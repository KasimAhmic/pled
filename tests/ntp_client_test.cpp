#include <cstdint>

#include <gtest/gtest.h>
#include <lwip/apps/sntp.h>
#include <lwip/tcp.h>

#include "lwipopts.h"
#include "platform/pico/ntp_client.hpp"
#include "platform/pico/ntp_hooks.h"

TEST(NtpClient, StartsOnceAndAdvancesUtcBetweenCorrections) {
  auto& clock = NtpClient::instance();
  EXPECT_STREQ(SNTP_SERVER_ADDRESS, "pool.ntp.org");
  EXPECT_EQ(SNTP_UPDATE_DELAY, 300000);
  EXPECT_EQ(SNTP_STARTUP_DELAY, 0);
  EXPECT_FALSE(clock.unix_time_us().has_value());
  fake_lwip::now = 1000;
  clock.start();
  clock.start();
  EXPECT_EQ(fake_sntp::starts, 1u);
  fake_sntp::available = true;
  fake_lwip::now += 5000;
  clock.start();
  clock.start();
  EXPECT_EQ(fake_sntp::starts, 2u);
  EXPECT_EQ(fake_sntp::mode, SNTP_OPMODE_POLL);

  SNTP_SET_SYSTEM_TIME_US(2000000000u, 750000u);
  fake_lwip::now += 300500;
  EXPECT_EQ(clock.unix_time_us(), 2000000301250000ull);
  std::uint32_t seconds{}, micros{};
  SNTP_GET_SYSTEM_TIME(seconds, micros);
  EXPECT_EQ(seconds, 2000000301u);
  EXPECT_EQ(micros, 250000u);
  SNTP_SET_SYSTEM_TIME_US(2000000300u, 0);
  EXPECT_EQ(clock.unix_time_us(), 2000000300000000ull);
}
