#include "http_server.hpp"

#include <print>

#include <lwip/apps/httpd.h>
#include <pico/cyw43_arch.h>

HttpServer::HttpServer()
    : initialized_{false} {}

void HttpServer::init() noexcept {
  if (this->initialized_) {
    return;
  }

  std::println("Initializing HTTP server...");

  cyw43_arch_lwip_begin();

  httpd_init();

  cyw43_arch_lwip_end();

  this->initialized_ = true;

  std::println("HTTP server initialized on port 80.");
}

[[nodiscard]] bool HttpServer::initialized() const noexcept { return this->initialized_; }
