#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "config_parser.hpp"

namespace pled {
  enum class Route { Index, Style, Script, Capabilities, Config, Apply, Save };

  struct Request {
    Route route{};
    std::size_t length{};
    bool gzip{};
    bool identity{true};
  };

  [[nodiscard]] unsigned parse_headers(std::string_view header, std::string_view local_host, Request& request);
  inline constexpr unsigned max_headers = 2048;

  class HttpInput {
  public:
    void reset();
    // Return 0 while incomplete, 200 for a complete request, or an HTTP error.
    [[nodiscard]] unsigned feed(std::string_view fragment, std::string_view host);

    [[nodiscard]] std::string_view body() const {
      return {this->bytes.data(), this->used_};
    }

    Request request{};
    // The connection reuses this storage for its response only after dispatch.
    std::array<char, ConfigParser::max_bytes> bytes{};

  private:
    bool headers_{true};
    std::size_t used_{};
  };
} // namespace pled
