// #include "hardware/pio.h"
// #include "pico/cyw43_arch.h"
// #include "pico/stdlib.h"
// #include <stdio.h>

// #include "blink.pio.h"
// #include "constants.hpp"

// void blink_pin_forever(PIO pio, uint sm, uint offset, uint pin, uint freq) {
//   blink_program_init(pio, sm, offset, pin);
//   pio_sm_set_enabled(pio, sm, true);

//   printf("Blinking pin %d at %d Hz\n", pin, freq);

//   // PIO counter program takes 3 more cycles in total than we pass as
//   // input (wait for n + 1; mov; jmp)
//   pio->txf[sm] = (125000000 / (2 * freq)) - 3;
// }

// int main() {
//   stdio_init_all();

//   // Initialise the Wi-Fi chip
//   if (cyw43_arch_init()) {
//     printf("Wi-Fi init failed\n");
//     return -1;
//   }

//   // PIO Blinking example
//   PIO pio = pio0;
//   uint offset = pio_add_program(pio, &blink_program);
//   printf("Loaded program at %d\n", offset);

// #ifdef PICO_DEFAULT_LED_PIN
//   blink_pin_forever(pio, 0, offset, PICO_DEFAULT_LED_PIN, 3);
// #else
//   blink_pin_forever(pio, 0, offset, 6, 3);
// #endif
//   // For more pio examples see
//   // https://github.com/raspberrypi/pico-examples/tree/master/pio

//   // Enable wifi station
//   cyw43_arch_enable_sta_mode();

//   printf("Connecting to Wi-Fi...\n");
//   if (cyw43_arch_wifi_connect_timeout_ms(WIFI_SSID, WIFI_PASSWORD,
//                                          CYW43_AUTH_WPA2_AES_PSK, 30000)) {
//     printf("Failed to connect to Wi-Fi.\n");
//     return 1;
//   } else {
//     printf("Connected to Wi-Fi.\n");
//     // Read the ip address in a human readable way
//     uint8_t *ip_address = (uint8_t *)&(cyw43_state.netif[0].ip_addr.addr);
//     printf("IP address %d.%d.%d.%d\n", ip_address[0], ip_address[1],
//            ip_address[2], ip_address[3]);
//   }

//   while (true) {
//     printf("Hello, world!\n");
//     sleep_ms(1000);
//   }
// }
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
