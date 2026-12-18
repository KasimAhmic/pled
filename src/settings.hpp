#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

#include "application.hpp"
#include "config_parser.hpp"
#include "configuration.hpp"
#include "record_store.hpp"

class Settings {
public:
  Settings(Application& app, pled::RecordStorage& fs);
  void restore();
  void update();
  [[nodiscard]] std::optional<pled::Error> apply(std::string_view json);
  [[nodiscard]] bool save();
  [[nodiscard]] std::string_view active() const;

  [[nodiscard]] bool pending() const {
    return this->applying_;
  }

  [[nodiscard]] bool success() const {
    return this->app_.last_apply_ok();
  }

  [[nodiscard]] bool saved() const {
    return this->saved_;
  }

  [[nodiscard]] pled::Resources resources() const {
    return this->app_.resources();
  }

private:
  Application& app_;
  pled::RecordStorage& fs_;
  pled::ConfigParser parser_;
  pled::Configuration staging_{};
  std::array<std::array<char, pled::ConfigParser::max_bytes>, 2> records_{};
  std::array<std::size_t, 2> sizes_{};
  unsigned current_{};
  bool applying_{}, saved_{}, restoring_{};
};
