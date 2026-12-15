#include "wifi.hpp"

#include <print>
#include <string>
#include <utility>

#include <lwip/ip4_addr.h>
#include <lwip/netif.h>
#include <pico/cyw43_arch.h>

WiFi::WiFi(std::string ssid, std::string password)
    : initialized_{false},
      previous_status_{CYW43_LINK_DOWN},
      ssid_{std::move(ssid)},
      password_{std::move(password)} {}

bool WiFi::init() noexcept {
  if (this->initialized_) {
    std::println("Wi-Fi already initialized.");
    return true;
  }

  std::println("Initializing Wi-Fi...");

  if (cyw43_arch_init_with_country(CYW43_COUNTRY_USA)) {
    std::println("Failed to initialize Wi-Fi.");
    return false;
  }

  cyw43_arch_enable_sta_mode();

  this->initialized_ = true;

  std::println("Wi-Fi initialized.");

  return true;
}

bool WiFi::connect() noexcept {
  if (!this->initialized_) {
    std::println("Wi-Fi not initialized.");
    return false;
  }

  if (this->connected()) {
    std::println("Already connected to Wi-Fi.");
    return true;
  }

  std::println("Connecting to Wi-Fi...");

  const int result = cyw43_arch_wifi_connect_async(this->ssid_.c_str(),
                                                   this->password_.c_str(),
                                                   CYW43_AUTH_WPA2_AES_PSK);

  if (result != PICO_OK) {
    std::println("Failed to initiate Wi-Fi connection: {}", result);
    return false;
  }

  this->previous_status_ = CYW43_LINK_DOWN;

  return true;
}

void WiFi::update() noexcept {
  if (!this->initialized_) {
    return;
  }

  char ip[16]{};

  cyw43_arch_lwip_begin();

  const int status = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);

  if (status == CYW43_LINK_UP && status != this->previous_status_) {
    ip4addr_ntoa_r(netif_ip4_addr(&cyw43_state.netif[CYW43_ITF_STA]), ip, sizeof(ip));
  }

  cyw43_arch_lwip_end();

  if (status == this->previous_status_) {
    return;
  }

  this->previous_status_ = status;

  switch (status) {

  case CYW43_LINK_UP:
    std::println("Connected to Wi-Fi. IP address: {}", ip);
    break;

  case CYW43_LINK_JOIN:
    std::println("Joining Wi-Fi network...");
    break;

  case CYW43_LINK_NOIP:
    std::println("Waiting for IP address...");
    break;

  case CYW43_LINK_NONET:
    std::println("Wi-Fi network not found.");
    break;

  case CYW43_LINK_BADAUTH:
    std::println("Wi-Fi authentication failed.");
    break;

  case CYW43_LINK_DOWN:
  case CYW43_LINK_FAIL:
    if (status == CYW43_LINK_DOWN) {
      std::println("Wi-Fi disconnected.");
    } else {
      std::println("Wi-Fi connection failed.");
    }

    (void)this->connect();

    break;

  default:
    std::println("Unknown Wi-Fi status: {}", status);
    break;
  }
}

void WiFi::disconnect() const noexcept {
  if (!this->initialized_) {
    return;
  }

  const int result = cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);

  if (result != 0) {
    std::println("Failed to disconnect from Wi-Fi: {}", result);
    return;
  }

  std::println("Disconnected from Wi-Fi.");
}

void WiFi::deinit() noexcept {
  if (!this->initialized_) {
    return;
  }

  cyw43_arch_deinit();

  this->initialized_ = false;
}

bool WiFi::initialized() const noexcept { return this->initialized_; }

bool WiFi::connected() const noexcept {
  return this->initialized_ && cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
}
