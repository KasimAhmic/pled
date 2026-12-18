#include "wifi.hpp"

#include <cstdio>

#include <lwip/ip4_addr.h>
#include <lwip/netif.h>
#include <pico/cyw43_arch.h>

#include "provisioning.hpp"
#include "usb_protocol.hpp"

WiFi::~WiFi() {
  if (this->initialized_) {
    cyw43_arch_deinit();
  }
}

bool WiFi::init() {
  if (!this->initialized_) {
    this->initialized_ = cyw43_arch_init_with_country(CYW43_COUNTRY_USA) == 0;

    if (this->initialized_) {
      cyw43_arch_enable_sta_mode();
    }
  }

  return this->initialized_;
}

bool WiFi::join(const pled::Credentials& settings) {
  if (!this->initialized_ || this->joined_) {
    return false;
  }

  this->joined_ = cyw43_arch_wifi_connect_async(settings.ssid.data(),
                                                settings.password.data(),
                                                CYW43_AUTH_WPA2_AES_PSK) == 0;

  return this->joined_;
}

pled::Link WiFi::link() {
  if (!this->joined_) {
    return pled::Link::Failed;
  }

  cyw43_arch_lwip_begin();
  const int status = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
  char ip[16]{};

  if (status == CYW43_LINK_UP && !this->reported_ip_) {
    this->reported_ip_ = ip4addr_ntoa_r(netif_ip4_addr(&cyw43_state.netif[CYW43_ITF_STA]), ip, sizeof(ip)) != nullptr;
  }

  cyw43_arch_lwip_end();

  if (ip[0]) {
    std::printf("Device address: http://%s/\n", ip);
  }

  if (status == CYW43_LINK_UP) {
    return pled::Link::Ready;
  }

  return status < 0 ? pled::Link::Failed : pled::Link::Waiting;
}

void WiFi::leave() {
  if (this->joined_) {
    cyw43_arch_lwip_begin();
    const int result = cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    cyw43_arch_lwip_end();
    this->joined_ = result != 0;

    if (!this->joined_) {
      // Drop the previous DHCP lease and netif link flags before checking a replacement.
      cyw43_arch_disable_sta_mode();
      cyw43_arch_enable_sta_mode();
      this->reported_ip_ = false;
    }
  }
}
