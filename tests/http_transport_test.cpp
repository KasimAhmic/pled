#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>

#include <gtest/gtest.h>
#include <lfs.h>
#include <lwip/arch.h>
#include <lwip/err.h>
#include <lwip/pbuf.h>
#include <lwip/tcp.h>

#include "../src/platform/pico/http_server.hpp"
#include "application.hpp"
#include "configuration.hpp"
#include "output_device.hpp"
#include "record_store.hpp"
#include "settings.hpp"

namespace {
  class Device final : public pled::OutputDevice {
  public:
    [[nodiscard]] pled::Resources resources() const override {
      return {.buses = 2};
    }

    bool idle(std::uint64_t) override {
      return true;
    }

    bool activate(const pled::Configuration&) override {
      return true;
    }

    void release(const pled::Configuration&) override {}

    void frame(const pled::Configuration&, std::uint64_t, std::uint8_t) override {
      ++this->frames;
    }

    unsigned frames{};
  };

  class Storage final : public pled::RecordStorage {
  public:
    std::expected<std::size_t, int> read_record(pled::Record, std::span<char>) override {
      return std::unexpected(LFS_ERR_NOENT);
    }

    int replace_record(pled::Record record, std::span<const char> bytes) override {
      if (record != pled::Record::Led) {
        return LFS_ERR_INVAL;
      }

      this->saved.assign(bytes.begin(), bytes.end());

      return LFS_ERR_OK;
    }

    std::string saved;
  };

  class Transport : public testing::Test {
  protected:
    Device device;
    Application app{this->device};
    Storage storage;
    Settings settings{this->app, this->storage};
    HttpServer http{this->settings};

    void SetUp() override {
      fake_lwip::now = 0;
      ASSERT_TRUE(this->http.init());
      ASSERT_TRUE(this->http.init());
    }

    static err_t accept(tcp_pcb& peer) {
      auto& listener = fake_lwip::listener;

      return listener.accept(listener.arg, &peer, ERR_OK);
    }

    static void receive(tcp_pcb& peer, std::string_view bytes) {
      ASSERT_NE(peer.receive, nullptr);
      ASSERT_LT(bytes.size(), 65536u);
      const auto byte_count = static_cast<u16_t>(bytes.size());
      pbuf packet{.payload = bytes.data(), .len = byte_count, .tot_len = byte_count};
      EXPECT_EQ(peer.receive(peer.arg, &peer, &packet, ERR_OK), ERR_OK);
      EXPECT_TRUE(packet.released);
    }

    void tick() {
      ++fake_lwip::now;
      this->app.update(fake_lwip::now * 1000);
      this->settings.update();
      this->http.update(fake_lwip::now);
    }

    void finish(tcp_pcb& peer) {
      for (unsigned tick_count = 0; tick_count < 300 && !peer.closed; ++tick_count) {
        this->tick();
      }

      EXPECT_TRUE(peer.closed);
      EXPECT_EQ(peer.arg, nullptr);
    }
  };

  TEST_F(Transport, ReusesEverySlotAfterDisconnectTimeoutAndBackpressure) {
    for (unsigned cycle = 0; cycle < 100; ++cycle) {
      const auto frames_before = this->device.frames;
      std::array<tcp_pcb, 4> peers;

      for (unsigned peer_index = 0; peer_index < 3; ++peer_index) {
        ASSERT_EQ(accept(peers[peer_index]), ERR_OK);
      }

      EXPECT_EQ(accept(peers[3]), ERR_ABRT);
      auto& first = peers[0];
      receive(first, "GET / HTTP/1.1\r\nHost: 10.0.0.1\r\nAccept-Encoding: gzip\r\n\r\n");
      first.window = 0;
      this->tick();
      EXPECT_TRUE(first.sent.empty());
      first.window = 20;
      this->finish(first);
      EXPECT_NE(first.sent.find("Content-Encoding: gzip"), std::string::npos);
      auto& reset = peers[1];
      reset.lost(reset.arg, ERR_ABRT);
      receive(peers[2], "GET ");
      fake_lwip::now += 10000;
      this->tick();
      EXPECT_TRUE(peers[2].closed);
      EXPECT_GT(this->device.frames, frames_before);
    }
  }

  TEST_F(Transport, AppliesFragmentedBodyAndSavesOnlyMatchingActiveState) {
    const std::string json = R"({"version":1,"brightness":42,"outputs":[],"regions":[]})";
    auto send              = [&](std::string_view route, std::string_view body, tcp_pcb& peer) {
      ASSERT_EQ(accept(peer), ERR_OK);
      std::string
          data = "POST /api/v1/" + std::string(route) +
                 " HTTP/1.1\r\nHost: 10.0.0.1\r\nContent-Type: application/json\r\nX-PLED: 1\r\nContent-Length: " +
                 std::to_string(body.size()) + "\r\n\r\n" + std::string(body);

      for (char byte : data) {
        receive(peer, {&byte, 1});
        this->tick();
      }

      this->finish(peer);
      EXPECT_EQ(peer.acked, data.size());
    };

    tcp_pcb apply, save, stale;
    send("apply", json, apply);
    EXPECT_NE(apply.sent.find(R"({"status":"applied"})"), std::string::npos);
    EXPECT_TRUE(this->storage.saved.empty());
    send("save", "{}", stale);
    EXPECT_NE(stale.sent.find("409 Conflict"), std::string::npos);
    EXPECT_TRUE(this->storage.saved.empty());
    send("save", json, save);
    EXPECT_EQ(this->storage.saved, json);
    EXPECT_NE(save.sent.find(R"({"status":"saved"})"), std::string::npos);
  }
} // namespace
