#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "usb_protocol.hpp"

namespace pled {
  enum class Link { Waiting, Ready, Failed };
  enum class Reply {
    None,
    Accepted,
    Saved,
    Busy,
    Invalid,
    UnsupportedAuth,
    Timeout,
    ConnectionFailed,
    StorageFailed,
    Initialized
  };

  [[nodiscard]] std::string_view reply_code(Reply response);

  class Network {
  public:
    virtual ~Network()                                           = default;
    [[nodiscard]] virtual bool join(const Credentials& settings) = 0;
    [[nodiscard]] virtual Link link()                            = 0;
    virtual void leave()                                         = 0;
  };

  class CredentialStorage {
  public:
    virtual ~CredentialStorage()                                = default;
    [[nodiscard]] virtual bool save(std::span<const char> data) = 0;
    [[nodiscard]] virtual bool initialize()                     = 0;
  };

  class Provisioning {
  public:
    Provisioning(Network& network, CredentialStorage& storage)
        : network_(network),
          storage_(storage) {}

    ~Provisioning();
    Provisioning(const Provisioning&)            = delete;
    Provisioning& operator=(const Provisioning&) = delete;

    void restore(std::string_view record);
    [[nodiscard]] Reply submit(std::string_view line);
    [[nodiscard]] Reply update(std::uint64_t now_ms);

    [[nodiscard]] bool online() const {
      return this->phase_ == Phase::Online;
    }

  private:
    enum class Phase { Idle, Join, Connecting, Online, Retry };
    Network& network_;
    CredentialStorage& storage_;
    std::optional<Credentials> saved_;
    std::optional<Credentials> candidate_;
    std::array<char, UsbLine::capacity> record_{};
    std::size_t record_size_{};
    Phase phase_{Phase::Idle};
    std::uint64_t started_{};

    Reply failed(Reply error);
    void clear_candidate();
  };
} // namespace pled
