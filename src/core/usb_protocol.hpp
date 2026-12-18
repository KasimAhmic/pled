#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace pled {
  void clear_secret(std::span<char> bytes);

  struct Credentials {
    std::array<char, 33> ssid{};
    std::array<char, 64> password{};
    ~Credentials();
  };

  enum class Command { Configure, InitializeStorage, Invalid, UnsupportedAuth };
  [[nodiscard]] Command parse_usb(std::string_view line, Credentials& output);

  class UsbLine {
  public:
    enum class Result { More, Complete, Oversized, Timeout };
    static constexpr std::size_t capacity = 512;
    ~UsbLine();
    [[nodiscard]] Result accept(char byte, std::uint64_t now_ms);
    [[nodiscard]] Result expire(std::uint64_t now_ms);

    [[nodiscard]] std::string_view line() const {
      return {this->bytes_.data(), this->used_};
    }

    void reset();

  private:
    std::array<char, capacity + 1> bytes_{};
    std::size_t used_{};
    std::uint64_t started_{};
    bool discard_{};
  };
} // namespace pled
