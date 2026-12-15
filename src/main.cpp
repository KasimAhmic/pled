#include <print>

#include <lfs.h>
#include <pico/stdio.h>
#include <pico/time.h>

#include "application.hpp"
#include "constants.hpp"
#include "file_system.hpp"
#include "http_server.hpp"
#include "wifi.hpp"

int main() {
  stdio_init_all();
  sleep_ms(5000);

  FileSystem fs{};
  fs.init();

  WiFi wifi{WIFI_SSID, WIFI_PASSWORD};
  HttpServer http_server{};

  if (wifi.init()) {
    http_server.init();

    if (!wifi.connect()) {
      std::println("Failed to connect to Wi-Fi.");
    }
  }

  Application app{fs, 6, 800000, 6};

  app.reset_leds();

  while (true) {
    wifi.update();
    app.update();
  }
}
