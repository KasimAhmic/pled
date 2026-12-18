#pragma once

#include <memory>
#include <optional>
#include <string_view>

#include "configuration.hpp"

namespace pled {
  // Scratch storage is allocated once, outside rendering and network callbacks.
  class ConfigParser {
  public:
    static constexpr unsigned max_bytes = 16384;
    ConfigParser();
    ~ConfigParser();
    ConfigParser(const ConfigParser&)            = delete;
    ConfigParser& operator=(const ConfigParser&) = delete;

    // Destination is staging space. Publish only after success.
    [[nodiscard]] std::optional<Error> parse(std::string_view bytes, Resources resources, Configuration& destination);

  private:
    struct Scratch;
    std::unique_ptr<Scratch> scratch_;
  };
} // namespace pled
