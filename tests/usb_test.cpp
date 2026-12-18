#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "provisioning.hpp"
#include "usb_protocol.hpp"

namespace {
  constexpr std::string_view
      request = R"({"version":1,"command":"wifi.configure","auth":"wpa2-psk","ssid":"Old","password":"a\"b\\cdef"})";
  constexpr std::string_view
      replacement = R"({"ssid":"New","command":"wifi.configure","password":"12345678","version":1,"auth":"wpa2-psk"})";

  TEST(UsbProtocol, SerialResponsesUseOnlyPublicStatusTokens) {
    using enum pled::Reply;
    EXPECT_EQ(pled::reply_code(None), "");
    EXPECT_EQ(pled::reply_code(Accepted), "accepted");
    EXPECT_EQ(pled::reply_code(Saved), "saved");
    EXPECT_EQ(pled::reply_code(Busy), "busy");
    EXPECT_EQ(pled::reply_code(Invalid), "invalid_input");
    EXPECT_EQ(pled::reply_code(UnsupportedAuth), "unsupported_auth");
    EXPECT_EQ(pled::reply_code(Timeout), "timeout");
    EXPECT_EQ(pled::reply_code(ConnectionFailed), "connection_failed");
    EXPECT_EQ(pled::reply_code(StorageFailed), "storage_failed");
    EXPECT_EQ(pled::reply_code(Initialized), "initialized");
  }

  TEST(UsbLine, DeliversMultipleFragmentedLinesAndDiscardsOverflow) {
    pled::UsbLine stream;
    using Result = pled::UsbLine::Result;
    std::string received;

    for (char byte : std::string("alpha\r\nbeta\n")) {
      if (stream.accept(byte, 42) == Result::Complete) {
        received.append(stream.line());
        stream.reset();
      }
    }

    EXPECT_EQ(received, "alphabeta");

    for (unsigned byte_index = 0; byte_index < pled::UsbLine::capacity; ++byte_index) {
      ASSERT_EQ(stream.accept('x', 0), Result::More);
    }

    EXPECT_EQ(stream.accept('x', 0), Result::Oversized);
    EXPECT_EQ(stream.accept('\n', 0), Result::More);
    EXPECT_EQ(stream.accept('x', 10), Result::More);
    EXPECT_EQ(stream.expire(5010), Result::Timeout);
    EXPECT_EQ(stream.accept('\n', 5011), Result::More);
    EXPECT_EQ(stream.accept('y', 5020), Result::More);
    EXPECT_EQ(stream.accept('\n', 5020), Result::Complete);
    EXPECT_EQ(stream.line(), "y");
  }

  TEST(UsbProtocol, RejectsMalformedRecordsAndPreservesCredentialBytes) {
    pled::Credentials credentials;
    ASSERT_EQ(pled::parse_usb(request, credentials), pled::Command::Configure);
    EXPECT_STREQ(credentials.password.data(), "a\"b\\cdef");

    for (auto input : {"{}",
                       "[]",
                       "{",
                       "null",
                       R"({"version":1,"version":1})",
                       R"({"ssid":{"ssid":"x"}})",
                       R"({"version":1,"command":"storage.initialize"})",
                       R"({"ssid":"a\u0000b"})"}) {
      EXPECT_EQ(pled::parse_usb(input, credentials), pled::Command::Invalid);
    }

    EXPECT_EQ(pled::parse_usb(R"({"auth":"open"})", credentials), pled::Command::UnsupportedAuth);
    EXPECT_EQ(pled::parse_usb(R"({"version":1,"command":"storage.initialize","confirm":"ERASE LITTLEFS"})",
                              credentials),
              pled::Command::InitializeStorage);
  }

  class Network final : public pled::Network {
  public:
    bool join(const pled::Credentials& value) override {
      this->ssid = value.ssid.data();

      return true;
    }

    pled::Link link() override {
      return this->state;
    }

    void leave() override {
      this->state = pled::Link::Waiting;
    }

    std::string ssid;
    pled::Link state{pled::Link::Waiting};
  };

  class Storage final : public pled::CredentialStorage {
  public:
    bool save(std::span<const char> bytes) override {
      if (this->fail) {
        return false;
      }

      this->record.assign(bytes.begin(), bytes.end());

      return true;
    }

    bool initialize() override {
      return false;
    }

    bool fail{};
    std::string record;
  };

  TEST(Provisioning, SavesAfterAssociationAndRollsBackFailedReplacement) {
    Network network;
    Storage storage;
    pled::Provisioning device(network, storage);
    using enum pled::Reply;
    EXPECT_EQ(device.submit(request), Accepted);
    EXPECT_EQ(device.submit(replacement), Busy);
    EXPECT_EQ(device.update(0), None);
    EXPECT_TRUE(storage.record.empty());
    network.state = pled::Link::Ready;
    EXPECT_EQ(device.update(1000), Saved);
    EXPECT_EQ(storage.record, request);

    EXPECT_EQ(device.submit(replacement), Accepted);
    EXPECT_EQ(device.update(1001), None);
    EXPECT_EQ(network.ssid, "New");
    EXPECT_EQ(device.update(31001), Timeout);
    EXPECT_EQ(device.update(31002), None);
    EXPECT_EQ(network.ssid, "Old");
    storage.fail = true;
    EXPECT_EQ(device.submit(replacement), Accepted);
    EXPECT_EQ(device.update(32000), None);
    network.state = pled::Link::Ready;
    EXPECT_EQ(device.update(32001), StorageFailed);
    EXPECT_EQ(storage.record, request);
    EXPECT_EQ(device.update(32002), None);
    EXPECT_EQ(network.ssid, "Old");

    storage.fail = false;
    EXPECT_EQ(device.submit(replacement), Accepted);
    EXPECT_EQ(device.update(33000), None);
    network.state = pled::Link::Ready;
    EXPECT_EQ(device.update(33001), Saved);
    EXPECT_EQ(storage.record, replacement);
    pled::Provisioning reboot(network, storage);
    reboot.restore(storage.record);
    EXPECT_EQ(reboot.update(0), None);
    EXPECT_EQ(network.ssid, "New");
  }
} // namespace

TEST(UsbProtocol, ChecksUtf8AndByteBoundariesWithoutTruncation) {
  const auto make_line = [](const std::string& ssid, const std::string& password) {
    return R"({"version":1,"command":"wifi.configure","auth":"wpa2-psk","ssid":")" + ssid + R"(","password":")" +
           password + R"("})";
  };

  pled::Credentials credentials;
  const auto longest = make_line(std::string(32, 's'), std::string(63, ' '));
  ASSERT_EQ(pled::parse_usb(longest, credentials), pled::Command::Configure);
  EXPECT_EQ(std::string_view(credentials.password.data()).size(), 63u);

  for (const auto& line : {make_line("", "12345678"),
                           make_line(std::string(33, 's'), "12345678"),
                           make_line("a", "1234567"),
                           make_line("a", std::string(64, 'p')),
                           make_line(std::string(1, static_cast<char>(0xff)), "12345678"),
                           make_line("a", R"(abc\u0000defg)")}) {
    EXPECT_EQ(pled::parse_usb(line, credentials), pled::Command::Invalid);
  }

  EXPECT_EQ(std::string_view(credentials.password.data()).size(), 63u);
}

TEST(Provisioning, RecoversFromRepeatedOutagesWithoutChangingSavedRecord) {
  Network network;
  Storage storage;
  pled::Provisioning device(network, storage);
  storage.record = request;
  device.restore(storage.record);
  std::uint64_t now = 0;

  for (unsigned attempt = 0; attempt < 25; ++attempt) {
    EXPECT_EQ(device.update(now++), pled::Reply::None);
    network.state = pled::Link::Ready;
    EXPECT_EQ(device.update(now++), pled::Reply::None);
    network.state = pled::Link::Failed;
    EXPECT_EQ(device.update(now++), pled::Reply::None);
    now += 5000;
    EXPECT_EQ(device.update(now++), pled::Reply::None);
    EXPECT_EQ(network.ssid, "Old");
  }

  EXPECT_EQ(storage.record, request);
  EXPECT_EQ(device.submit(replacement), pled::Reply::Accepted);
  EXPECT_EQ(device.update(now++), pled::Reply::None);
  network.state = pled::Link::Failed;
  EXPECT_EQ(device.update(now++), pled::Reply::ConnectionFailed);
  EXPECT_EQ(device.update(now), pled::Reply::None);
  EXPECT_EQ(network.ssid, "Old");
}
