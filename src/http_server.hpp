#pragma once

class HttpServer {
public:
  explicit HttpServer();
  ~HttpServer() = default;

  HttpServer(const HttpServer&)            = delete;
  HttpServer& operator=(const HttpServer&) = delete;

  void init() noexcept;

  [[nodiscard]] bool initialized() const noexcept;

private:
  bool initialized_;
};
