#pragma once

#include <string>

class WiFi {
public:
  explicit WiFi(std::string ssid, std::string password);
  ~WiFi() = default;

  WiFi(const WiFi&)            = delete;
  WiFi& operator=(const WiFi&) = delete;

  [[nodiscard]] bool init() noexcept;
  [[nodiscard]] bool connect() noexcept;
  void update() noexcept;
  void disconnect() const noexcept;
  void deinit() noexcept;

  [[nodiscard]] bool initialized() const noexcept;
  [[nodiscard]] bool connected() const noexcept;

private:
  bool initialized_;
  mutable int previous_status_;
  const std::string ssid_;
  const std::string password_;
};
