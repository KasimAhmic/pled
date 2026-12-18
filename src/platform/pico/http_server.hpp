#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <lwip/err.h>
#include <lwip/pbuf.h>
#include <lwip/tcp.h>

#include "http.hpp"
#include "settings.hpp"

class HttpServer {
public:
  explicit HttpServer(Settings& settings)
      : settings_(settings) {}

  ~HttpServer();
  HttpServer(const HttpServer&)            = delete;
  HttpServer& operator=(const HttpServer&) = delete;

  [[nodiscard]] bool init();
  void update(std::uint64_t now_ms);

private:
  enum class State { Receiving, Dispatch, Applying, Sending };

  struct Client {
    tcp_pcb* pcb{}; // Borrowed until close/abort or lwIP's error callback.
    State state{};
    pled::HttpInput input;
    std::array<char, 384> response_header{};
    std::size_t sent{};
    unsigned error{};
    std::uint64_t started{};
    std::string_view header, body;
  };

  Settings& settings_;
  tcp_pcb* listener_{};
  std::array<Client, 3> clients_{};

  static err_t accept(void* arg, tcp_pcb* pcb, err_t error);
  static err_t receive(void* arg, tcp_pcb* pcb, pbuf* data, err_t error);
  static void lost(void* arg, err_t error);
  static void abort(Client& client);
  static void detach(tcp_pcb* pcb);
  static void respond(Client& client, unsigned status, std::string_view type, std::string_view body, bool gzip = false);
  static void reject(Client& client, unsigned status, std::string_view code = "request_rejected", unsigned index = 0);
  void dispatch(Client& client);
  static void send(Client& client);
};
