#include <array>
#include <cstdint>
#include <cstdio>
#include <span>

#include <hardware/timer.h>
#include <lfs.h>
#include <pico/cyw43_arch.h>
#include <pico/stdio.h>
#include <pico/stdio_usb.h>

#include "application.hpp"
#include "file_system.hpp"
#include "http_server.hpp"
#include "led_outputs.hpp"
#include "ntp_client.hpp"
#include "provisioning.hpp"
#include "record_store.hpp"
#include "settings.hpp"
#include "usb_protocol.hpp"
#include "wifi.hpp"

namespace {
  class LocalStorage final : public pled::CredentialStorage {
  public:
    explicit LocalStorage(FileSystem& fs)
        : fs_(fs) {}

    void restore(pled::Provisioning& provisioning) {
      if (!this->fs_.mounted()) {
        return;
      }

      const auto count = this->fs_.read_record(pled::Record::WiFi, this->buffer_);

      if (count) {
        provisioning.restore({this->buffer_.data(), *count});
      } else if (count.error() != LFS_ERR_NOENT) {
        std::puts("Could not read Wi-Fi settings.");
      }

      pled::clear_secret(this->buffer_);
    }

    bool save(std::span<const char> data) override {
      return this->fs_.mounted() && this->fs_.replace_record(pled::Record::WiFi, data) == LFS_ERR_OK;
    }

    bool initialize() override {
      return !this->fs_.mounted() && this->fs_.format() == LFS_ERR_OK && this->fs_.mount() == LFS_ERR_OK;
    }

  private:
    FileSystem& fs_;
    std::array<char, pled::UsbLine::capacity> buffer_{};
  };

  void reply(pled::Reply response) {
    const auto code = pled::reply_code(response);

    if (code.empty()) {
      return;
    }

    std::printf("@pled {\"version\":1,\"status\":\"%.*s\"}\n", static_cast<int>(code.size()), code.data());
  }

  class SerialInput {
  public:
    void poll(pled::Provisioning& provisioning, std::uint64_t now) {
      if (!stdio_usb_connected()) {
        if (this->connected_) {
          this->line_.reset();
        }

        this->connected_ = false;

        return;
      }

      this->connected_ = true;
      using Result     = pled::UsbLine::Result;

      if (this->line_.expire(now) == Result::Timeout) {
        reply(pled::Reply::Timeout);
      }

      for (unsigned byte_index = 0; byte_index < 64; ++byte_index) {
        const int byte = getchar_timeout_us(0);

        if (byte < 0) {
          break;
        }

        switch (this->line_.accept(static_cast<char>(byte), now)) {
        case Result::More: {
          break;
        }

        case Result::Oversized: {
          reply(pled::Reply::Invalid);
          break;
        }

        case Result::Timeout: {
          reply(pled::Reply::Timeout);
          break;
        }

        case Result::Complete: {
          reply(provisioning.submit(this->line_.line()));
          this->line_.reset();
          break;
        }
        }
      }
    }

  private:
    pled::UsbLine line_;
    bool connected_{};
  };
} // namespace

int main() {
  const bool usb_ready = stdio_init_all();

  // These fixed-capacity objects live in static RAM. Only the main loop accesses them.
  static FileSystem fs;

  if (const int result = fs.mount(); result != LFS_ERR_OK) {
    std::printf("Storage unavailable (mount error %d).\n", result);
  }

  static WiFi wifi;
  static LocalStorage storage(fs);
  static pled::Provisioning provisioning(wifi, storage);
  static SerialInput serial;
  const bool radio = wifi.init();
  static LedOutputs outputs;
  outputs.initialize();
  static Application app(outputs);
  static Settings settings(app, fs);
  static HttpServer http_server(settings);
  settings.restore();
  storage.restore(provisioning);

  if (radio && !http_server.init()) {
    std::puts("HTTP listener unavailable.");
  }

  while (true) {
    if (radio) {
      cyw43_arch_poll();
    }

    app.update(time_us_64(), NtpClient::instance().unix_time_us());
    settings.update();
    const auto now = time_us_64() / 1000;
    http_server.update(now);

    if (usb_ready) {
      serial.poll(provisioning, now);
    }

    reply(provisioning.update(now));

    if (provisioning.online()) {
      NtpClient::instance().start();
    }
  }
}
