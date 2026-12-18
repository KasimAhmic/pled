#include "provisioning.hpp"

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>

#include "usb_protocol.hpp"

namespace pled {
  std::string_view reply_code(Reply response) {
    using enum Reply;

    switch (response) {
    case None: {
      return {};
    }

    case Accepted: {
      return "accepted";
    }

    case Saved: {
      return "saved";
    }

    case Busy: {
      return "busy";
    }

    case Invalid: {
      return "invalid_input";
    }

    case UnsupportedAuth: {
      return "unsupported_auth";
    }

    case Timeout: {
      return "timeout";
    }

    case ConnectionFailed: {
      return "connection_failed";
    }

    case StorageFailed: {
      return "storage_failed";
    }

    case Initialized: {
      return "initialized";
    }
    }

    return "invalid_input";
  }

  Provisioning::~Provisioning() {
    this->clear_candidate();
  }

  void Provisioning::clear_candidate() {
    this->candidate_.reset();
    clear_secret(this->record_);
    this->record_size_ = 0;
  }

  void Provisioning::restore(std::string_view record) {
    Credentials credentials;

    if (parse_usb(record, credentials) == Command::Configure) {
      this->saved_ = credentials;
      this->phase_ = Phase::Join;
    }
  }

  Reply Provisioning::submit(std::string_view line) {
    if (this->candidate_) {
      return Reply::Busy;
    }

    Credentials credentials;

    switch (parse_usb(line, credentials)) {
    case Command::Invalid: {
      return Reply::Invalid;
    }

    case Command::UnsupportedAuth: {
      return Reply::UnsupportedAuth;
    }

    case Command::InitializeStorage: {
      return this->storage_.initialize() ? Reply::Initialized : Reply::StorageFailed;
    }

    case Command::Configure: {
      break;
    }
    }

    this->candidate_ = credentials;
    std::ranges::copy(line, this->record_.begin());
    this->record_size_ = line.size();
    this->phase_       = Phase::Join;

    return Reply::Accepted;
  }

  Reply Provisioning::failed(Reply error) {
    const bool provisioning = this->candidate_.has_value();
    this->clear_candidate();
    this->network_.leave();

    if (this->saved_) {
      this->phase_ = provisioning ? Phase::Join : Phase::Retry;
    } else {
      this->phase_ = Phase::Idle;
    }

    return provisioning ? error : Reply::None;
  }

  Reply Provisioning::update(std::uint64_t now_ms) {
    switch (this->phase_) {
    case Phase::Idle: {
      break;
    }

    case Phase::Join: {
      this->network_.leave();
      this->started_ = now_ms;

      if (!this->network_.join(this->candidate_ ? *this->candidate_ : *this->saved_)) {
        return this->failed(Reply::ConnectionFailed);
      }

      this->phase_ = Phase::Connecting;
      break;
    }

    case Phase::Connecting: {
      if (now_ms - this->started_ >= 30000) {
        this->started_ = now_ms;

        return this->failed(Reply::Timeout);
      }

      const auto link = this->network_.link();

      if (link == Link::Failed) {
        this->started_ = now_ms;

        return this->failed(Reply::ConnectionFailed);
      }

      if (link == Link::Ready) {
        if (this->candidate_) {
          if (!this->storage_.save(std::span(this->record_).first(this->record_size_))) {
            return this->failed(Reply::StorageFailed);
          }

          this->saved_ = *this->candidate_;
          this->clear_candidate();
          this->phase_ = Phase::Online;

          return Reply::Saved;
        }

        this->phase_ = Phase::Online;
      }

      break;
    }

    case Phase::Online: {
      if (this->network_.link() != Link::Ready) {
        this->started_ = now_ms;
        this->phase_   = Phase::Retry;
      }

      break;
    }

    case Phase::Retry: {
      if (now_ms - this->started_ >= 5000) {
        this->phase_ = Phase::Join;
      }

      break;
    }
    }

    return Reply::None;
  }
} // namespace pled
