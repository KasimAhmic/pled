#pragma once

#include "provisioning.hpp"
#include "usb_protocol.hpp"

class WiFi final : public pled::Network {
public:
  WiFi() = default;
  ~WiFi() override;
  WiFi(const WiFi&)            = delete;
  WiFi& operator=(const WiFi&) = delete;

  [[nodiscard]] bool init();
  [[nodiscard]] bool join(const pled::Credentials& settings) override;
  [[nodiscard]] pled::Link link() override;
  void leave() override;

private:
  bool initialized_{};
  bool joined_{};
  bool reported_ip_{};
};
