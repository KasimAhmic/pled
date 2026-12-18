#include "settings.hpp"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <string_view>

#include <lfs.h>

#include "application.hpp"
#include "configuration.hpp"
#include "record_store.hpp"

Settings::Settings(Application& app, pled::RecordStorage& fs)
    : app_(app),
      fs_(fs) {
  constexpr std::string_view empty = R"({"version":1,"brightness":255,"outputs":[],"regions":[]})";
  std::ranges::copy(empty, this->records_[0].begin());
  this->sizes_[0] = empty.size();
}

void Settings::restore() {
  auto& bytes      = this->records_[1 - this->current_];
  const auto count = this->fs_.read_record(pled::Record::Led, bytes);

  if (!count) {
    if (count.error() != LFS_ERR_NOENT) {
      std::puts("LED settings unreadable.");
    }

    return;
  }

  if (this->apply({bytes.data(), *count})) {
    std::puts("Saved LED settings invalid.");

    return;
  }

  this->restoring_ = true;
}

std::optional<pled::Error> Settings::apply(std::string_view json) {
  if (this->applying_) {
    return pled::Error{"busy"};
  }

  if (const auto error = this->parser_.parse(json, this->resources(), this->staging_)) {
    return error;
  }

  if (const auto error = this->app_.apply(this->staging_)) {
    return error;
  }

  auto& next = this->records_[1 - this->current_];

  if (json.data() != next.data()) {
    std::ranges::copy(json, next.begin());
  }

  this->sizes_[1 - this->current_] = json.size();
  this->applying_                  = true;

  return std::nullopt;
}

void Settings::update() {
  if (this->applying_ && !this->app_.busy()) {
    if (this->app_.last_apply_ok()) {
      this->current_ = 1 - this->current_;
      this->saved_   = this->restoring_;
    }

    if (this->app_.rollback_failed()) {
      constexpr std::string_view empty = R"({"version":1,"brightness":255,"outputs":[],"regions":[]})";
      std::ranges::copy(empty, this->records_[this->current_].begin());
      this->sizes_[this->current_] = empty.size();
      this->saved_                 = false;
    }

    this->applying_  = false;
    this->restoring_ = false;
  }
}

std::string_view Settings::active() const {
  return {this->records_[this->current_].data(), this->sizes_[this->current_]};
}

bool Settings::save() {
  if (this->applying_) {
    return false;
  }

  this->saved_ = this->fs_.replace_record(pled::Record::Led, this->active()) == LFS_ERR_OK;

  return this->saved_;
}
