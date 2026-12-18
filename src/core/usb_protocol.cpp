#include "usb_protocol.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace pled {
  void clear_secret(std::span<char> bytes) {
    for (char& byte : bytes) {
      // Volatile stores keep the wipe observable even at end of lifetime.
      volatile char& destination = byte;
      destination                = 0;
    }
  }

  Credentials::~Credentials() {
    clear_secret(this->password);
    clear_secret(this->ssid);
  }

  UsbLine::~UsbLine() {
    this->reset();
  }

  void UsbLine::reset() {
    clear_secret(this->bytes_);
    this->used_    = 0;
    this->discard_ = false;
  }

  UsbLine::Result UsbLine::expire(std::uint64_t now_ms) {
    if (!this->discard_ && this->used_ != 0 && now_ms - this->started_ >= 5000) {
      this->reset();
      this->discard_ = true;

      return Result::Timeout;
    }

    return Result::More;
  }

  UsbLine::Result UsbLine::accept(char byte, std::uint64_t now_ms) {
    const auto expired = this->expire(now_ms);

    if (this->discard_) {
      if (byte == '\n') {
        this->reset();
      }

      return expired;
    }

    if (byte == '\n') {
      if (this->used_ > 0 && this->bytes_[this->used_ - 1] == '\r') {
        --this->used_;
      }

      return Result::Complete;
    }

    if ((this->used_ == capacity && byte != '\r') || this->used_ == this->bytes_.size()) {
      this->reset();
      this->discard_ = true;

      return Result::Oversized;
    }

    if (this->used_ == 0) {
      this->started_ = now_ms;
    }

    this->bytes_[this->used_++] = byte;

    return Result::More;
  }
} // namespace pled

namespace {
  using Json = nlohmann::json;

  class Reader : public Json::json_sax_t {
  public:
    bool null() override {
      return false;
    }

    bool boolean(bool) override {
      return false;
    }

    bool number_integer(number_integer_t) override {
      return false;
    }

    bool number_float(number_float_t, const string_t&) override {
      return false;
    }

    bool binary(binary_t&) override {
      return false;
    }

    bool start_array(std::size_t) override {
      return false;
    }

    bool end_array() override {
      return false;
    }

    bool parse_error(std::size_t, const std::string&, const Json::exception&) override {
      return false;
    }

    bool start_object(std::size_t) override {
      if (this->started_) {
        return false;
      }

      this->started_ = true;

      return true;
    }

    bool key(string_t& value) override {
      constexpr std::array<std::string_view, 6> fields{"version", "command", "auth", "ssid", "password", "confirm"};
      const auto found = std::ranges::find(fields, value);

      if (found == fields.end()) {
        return false;
      }

      this->field_ = static_cast<std::size_t>(found - fields.begin());

      if (this->seen_.test(this->field_)) {
        return false;
      }

      this->seen_.set(this->field_);

      return true;
    }

    bool number_unsigned(number_unsigned_t value) override {
      return this->field_ == 0 && value == 1;
    }

    bool string(string_t& value) override {
      switch (this->field_) {
      case 1: {
        if (value == "wifi.configure") {
          this->command = pled::Command::Configure;
        } else if (value == "storage.initialize") {
          this->command = pled::Command::InitializeStorage;
        } else {
          return false;
        }

        return true;
      }

      case 2: {
        if (value != "wpa2-psk") {
          this->unsupported_auth = true;

          return false;
        }

        return true;
      }

      case 3: {
        if (value.empty() || value.size() >= this->credentials.ssid.size() || value.find('\0') != std::string::npos) {
          return false;
        }

        std::ranges::copy(value, this->credentials.ssid.begin());

        return true;
      }

      case 4: {
        const bool
            valid = value.size() >= 8 && value.size() < this->credentials.password.size() &&
                    std::ranges::
                        all_of(value, [](unsigned char character) { return character >= 32 && character <= 126; });

        if (valid) {
          std::ranges::copy(value, this->credentials.password.begin());
        }

        pled::clear_secret(value);

        return valid;
      }

      case 5: {
        return value == "ERASE LITTLEFS";
      }

      default: {
        return false;
      }
      }
    }

    bool end_object() override {
      return (this->command == pled::Command::Configure && this->seen_.to_ulong() == 0b011111) ||
             (this->command == pled::Command::InitializeStorage && this->seen_.to_ulong() == 0b100011);
    }

    pled::Credentials credentials{};
    pled::Command command{pled::Command::Invalid};
    bool unsupported_auth{};

  private:
    bool started_{};
    std::size_t field_{6};
    std::bitset<6> seen_{};
  };
} // namespace

pled::Command pled::parse_usb(std::string_view line, Credentials& output) {
  if (line.empty() || line.size() > UsbLine::capacity || line.find('\0') != std::string_view::npos) {
    return Command::Invalid;
  }

  Reader reader;

  if (!Json::sax_parse(line.begin(), line.end(), &reader)) {
    return reader.unsupported_auth ? Command::UnsupportedAuth : Command::Invalid;
  }

  if (reader.command == Command::Configure) {
    output = reader.credentials;
  }

  return reader.command;
}
