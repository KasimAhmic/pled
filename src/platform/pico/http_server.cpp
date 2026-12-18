#include "http_server.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

#include <hardware/timer.h>
#include <lwip/arch.h>
#include <lwip/err.h>
#include <lwip/ip4_addr.h>
#include <lwip/ip_addr.h>
#include <lwip/pbuf.h>
#include <lwip/tcp.h>
#include <lwip/tcpbase.h>

#include "config_parser.hpp"
#include "configuration.hpp"
#include "http.hpp"
#include "web_assets.hpp"

namespace {
  template <std::size_t capacity>
  std::string_view asset(const std::uint8_t (&data)[capacity]) {
    return {reinterpret_cast<const char*>(data), capacity};
  }

  const char* reason(unsigned status) {
    switch (status) {
    case 200: {
      return "OK";
    }

    case 400: {
      return "Bad Request";
    }

    case 403: {
      return "Forbidden";
    }

    case 404: {
      return "Not Found";
    }

    case 405: {
      return "Method Not Allowed";
    }

    case 406: {
      return "Not Acceptable";
    }

    case 409: {
      return "Conflict";
    }

    case 411: {
      return "Length Required";
    }

    case 413: {
      return "Content Too Large";
    }

    case 415: {
      return "Unsupported Media Type";
    }

    case 422: {
      return "Unprocessable Content";
    }

    case 431: {
      return "Headers Too Large";
    }

    default: {
      return "Service Unavailable";
    }
    }
  }
} // namespace

bool HttpServer::init() {
  if (this->listener_) {
    return true;
  }

  tcp_pcb* pcb = tcp_new_ip_type(IPADDR_TYPE_V4);

  if (!pcb) {
    return false;
  }

  if (tcp_bind(pcb, IP_ANY_TYPE, 80) != ERR_OK) {
    tcp_abort(pcb);

    return false;
  }

  this->listener_ = tcp_listen(pcb);

  if (!this->listener_) {
    tcp_abort(pcb);

    return false;
  }

  tcp_arg(this->listener_, this);
  tcp_accept(this->listener_, accept);

  return true;
}

void HttpServer::detach(tcp_pcb* pcb) {
  tcp_arg(pcb, nullptr);
  tcp_recv(pcb, nullptr);
  tcp_err(pcb, nullptr);
}

void HttpServer::abort(Client& client) {
  if (client.pcb) {
    detach(client.pcb);
    tcp_abort(client.pcb);
    client.pcb = nullptr;
  }
}

HttpServer::~HttpServer() {
  for (auto& client : this->clients_) {
    abort(client);
  }

  if (this->listener_) {
    tcp_arg(this->listener_, nullptr);
    tcp_accept(this->listener_, nullptr);
    (void)tcp_close(this->listener_);
  }
}

err_t HttpServer::accept(void* arg, tcp_pcb* pcb, err_t error) {
  if (!pcb) {
    return ERR_VAL;
  }

  auto& server = *static_cast<HttpServer*>(arg);

  for (auto& client : server.clients_) {
    if (!client.pcb && error == ERR_OK) {
      client.pcb = pcb;
      client.input.reset();
      client.error   = 0;
      client.state   = State::Receiving;
      client.started = time_us_64() / 1000;
      tcp_arg(pcb, &client);
      tcp_recv(pcb, receive);
      tcp_err(pcb, lost);

      return ERR_OK;
    }
  }

  tcp_abort(pcb);

  return ERR_ABRT;
}

void HttpServer::lost(void* arg, err_t) {
  static_cast<Client*>(arg)->pcb = nullptr;
}

err_t HttpServer::receive(void* arg, tcp_pcb* pcb, pbuf* data, err_t error) {
  auto& client = *static_cast<Client*>(arg);

  if (!data) {
    if (client.state == State::Receiving) {
      client.error = 400;
    }

    return ERR_OK;
  }

  if (error != ERR_OK) {
    client.error = 400;
  }

  char host[16]{};

  if (!ip4addr_ntoa_r(ip_2_ip4(&pcb->local_ip), host, sizeof(host))) {
    client.error = 400;
  }

  for (const auto* chunk = data; chunk && !client.error; chunk = chunk->next) {
    if (client.state == State::Dispatch && chunk->len) {
      client.error = 400;
      break;
    }

    if (client.state != State::Receiving) {
      break;
    }

    const auto status = client.input.feed({static_cast<const char*>(chunk->payload), chunk->len}, host);

    if (status == 200) {
      client.state = State::Dispatch;
    } else if (status != 0) {
      client.error = status;
    }
  }

  tcp_recved(pcb, data->tot_len);
  pbuf_free(data);

  return ERR_OK;
}

void HttpServer::respond(Client& client, unsigned status, std::string_view type, std::string_view body, bool gzip) {
  const int size = std::snprintf(client.response_header.data(),
                                 client.response_header.size(),
                                 "HTTP/1.1 %u %s\r\nContent-Type: %.*s\r\nContent-Length: %u\r\n%sVary: "
                                 "Accept-Encoding\r\nCache-Control: no-store\r\nConnection: "
                                 "close\r\nX-Content-Type-Options: nosniff\r\n\r\n",
                                 status,
                                 reason(status),
                                 static_cast<int>(type.size()),
                                 type.data(),
                                 static_cast<unsigned>(body.size()),
                                 gzip ? "Content-Encoding: gzip\r\n" : "");

  if (size < 0 || static_cast<std::size_t>(size) >= client.response_header.size()) {
    abort(client);

    return;
  }

  client.header = {client.response_header.data(), static_cast<std::size_t>(size)};
  client.body   = body;
  client.sent   = 0;
  client.state  = State::Sending;
}

void HttpServer::reject(Client& client, unsigned status, std::string_view code, unsigned index) {
  // Codes and messages come exclusively from firmware, so untrusted JSON never enters the response.
  const char* field   = "request";
  const char* message = reason(status);

  if (code == "pin_conflict" || code == "pwm_conflict") {
    field   = "outputs";
    message = "Choose an exposed, unassigned GPIO and a free PWM channel.";
  } else if (code == "invalid_output" || code == "invalid_signaling" || code == "pixel_limit" || code == "bus_limit") {
    field   = "outputs";
    message = "Check protocol, channel order, drive, pixel count, power schedule and available buses.";
  } else if (code == "invalid_schedule") {
    field   = "globalSchedule";
    message = "Choose a supported policy and distinct daily on/off minutes between 0 and 1439.";
  } else if (code == "invalid_time_zone") {
    field   = "timeZone";
    message = "Choose an installation timezone from the firmware's zone list.";
  } else if (code == "overlap" || code == "invalid_region" || code == "region_range") {
    field   = "regions";
    message = "Choose a valid pixel range without overlapping another override of the same type.";
  } else if (code == "storage_failed") {
    message = "Check the LittleFS mount and free space, then retry Save.";
  } else if (code == "activation_failed") {
    message = "Read back the active configuration and check peripheral availability.";
  } else if (code == "active_changed") {
    message = "Fetch the current configuration before saving.";
  } else if (code == "busy") {
    message = "Wait for the current Apply operation to finish.";
  } else if (code == "invalid_json" || code == "invalid_schema") {
    message = "Use complete version-one JSON with unique keys and valid field types.";
  } else if (code == "power_budget" || code == "voltage_mismatch" || code == "gpio_current" || code == "load_limits" ||
             code == "rail_unavailable" || code == "invalid_power" || code == "supply_limits") {
    field   = "power";
    message = "Review supply topology, load ratings, GPIO drive and wiring limits.";
  }

  const int size = std::snprintf(client.input.bytes.data(),
                                 client.input.bytes.size(),
                                 R"({"code":"%.*s","path":"/%s/%u","message":"%s"})",
                                 static_cast<int>(code.size()),
                                 code.data(),
                                 field,
                                 index,
                                 message);

  if (size < 0 || static_cast<std::size_t>(size) >= client.input.bytes.size()) {
    abort(client);

    return;
  }

  respond(client, status, "application/json", {client.input.bytes.data(), static_cast<std::size_t>(size)});
}

void HttpServer::dispatch(Client& client) {
  using enum pled::Route;
  const bool gzip = client.input.request.gzip;

  if (!client.input.request.identity && (!gzip || client.input.request.route >= Capabilities)) {
    reject(client, 406);

    return;
  }

  switch (client.input.request.route) {
  case Index: {
    respond(client, 200, "text/html; charset=utf-8", gzip ? asset(assets::index_gzip) : asset(assets::index), gzip);
    break;
  }

  case Style: {
    respond(client, 200, "text/css; charset=utf-8", gzip ? asset(assets::style_gzip) : asset(assets::style), gzip);
    break;
  }

  case Script: {
    respond(client,
            200,
            "text/javascript; charset=utf-8",
            gzip ? asset(assets::script_gzip) : asset(assets::script),
            gzip);
    break;
  }

  case Capabilities: {
    const auto resources = this->settings_.resources();
    char mapping[160]{};
    unsigned used = 0;

    for (unsigned gpio = 0; gpio < 29; ++gpio) {
      const int written = std::snprintf(mapping + used,
                                        sizeof(mapping) - used,
                                        "%s%u",
                                        gpio ? "," : "",
                                        pled::header_pin(gpio).value_or(0));

      if (written < 0 || static_cast<unsigned>(written) >= sizeof(mapping) - used) {
        reject(client, 503);

        return;
      }

      used += static_cast<unsigned>(written);
    }

    const int
        size = std::snprintf(client.input.bytes.data(),
                             client.input.bytes.size(),
                             "{\"version\":1,\"maxOutputs\":%u,\"maxPixels\":%u,\"maxRegions\":%u,\"scheduling\":true,"
                             "\"maxKeyframes\":8,\"maxBytes\":%"
                             "u,\"buses\":%u,\"reservedGpio\":%lu,\"reservedPwm\":%u,\"headerPins\":[%s],\"saved\":%s}",
                             pled::max_outputs,
                             pled::max_pixels,
                             pled::max_regions,
                             pled::ConfigParser::max_bytes,
                             resources.buses,
                             static_cast<unsigned long>(resources.reserved_gpio),
                             static_cast<unsigned>(resources.reserved_pwm_channels),
                             mapping,
                             this->settings_.saved() ? "true" : "false");

    if (size < 0 || static_cast<std::size_t>(size) >= client.input.bytes.size()) {
      reject(client, 503);
    } else {
      respond(client, 200, "application/json", {client.input.bytes.data(), static_cast<std::size_t>(size)});
    }

    break;
  }

  case Config: {
    const auto json = this->settings_.active();
    std::ranges::copy(json, client.input.bytes.begin());
    respond(client, 200, "application/json", {client.input.bytes.data(), json.size()});
    break;
  }

  case Apply: {
    if (const auto error = this->settings_.apply(client.input.body())) {
      reject(client, error->code == "busy" ? 409 : 422, error->code, error->index);
    } else {
      client.state = State::Applying;
    }

    break;
  }

  case Save: {
    if (client.input.body() != this->settings_.active()) {
      reject(client, 409, "active_changed");
    } else if (this->settings_.pending()) {
      reject(client, 409, "busy");
    } else if (!this->settings_.save()) {
      reject(client, 503, "storage_failed");
    } else {
      respond(client, 200, "application/json", R"({"status":"saved"})");
    }

    break;
  }
  }
}

void HttpServer::send(Client& client) {
  const auto cursor = client.sent;
  const auto part   = cursor < client.header.size() ? client.header.substr(cursor)
                                                    : client.body.substr(cursor - client.header.size());

  if (part.empty()) {
    auto* pcb = client.pcb;
    detach(pcb);

    if (tcp_close(pcb) != ERR_OK) {
      tcp_arg(pcb, &client);
      tcp_recv(pcb, receive);
      tcp_err(pcb, lost);
    } else {
      client.pcb = nullptr;
    }

    return;
  }

  const auto length = static_cast<u16_t>(std::min<std::size_t>({part.size(), tcp_sndbuf(client.pcb), 1460u}));

  if (!length) {
    return;
  }

  const auto result = tcp_write(client.pcb, part.data(), length, TCP_WRITE_FLAG_COPY);

  if (result == ERR_OK) {
    client.sent += length;
    const auto flush = tcp_output(client.pcb);

    if (flush != ERR_OK && flush != ERR_MEM) {
      abort(client);
    }
  } else if (result != ERR_MEM) {
    abort(client);
  }
}

void HttpServer::update(std::uint64_t now_ms) {
  if (!this->settings_.pending()) {
    for (auto& client : this->clients_) {
      if (client.pcb && client.state == State::Applying) {
        if (this->settings_.success()) {
          respond(client, 200, "application/json", R"({"status":"applied"})");
        } else {
          reject(client, 503, "activation_failed");
        }
      }
    }
  }

  for (auto& client : this->clients_) {
    if (!client.pcb) {
      continue;
    }

    if (now_ms - client.started >= 10000) {
      abort(client);
      continue;
    }

    if (client.error) {
      reject(client, client.error);
      client.error = 0;
    } else if (client.state == State::Dispatch) {
      this->dispatch(client);
    }

    if (client.pcb && client.state == State::Sending) {
      send(client);
    }
  }
}
