#pragma once

#include <cstdint>
#include <string>

#include <lwip/arch.h>
#include <lwip/err.h>
#include <lwip/pbuf.h>
#include <lwip/tcpbase.h>

// Test doubles for the raw lwIP calls used by HttpServer. Each test owns its peer PCBs.
struct tcp_pcb {
  void* arg{};
  err_t (*accept)(void*, tcp_pcb*, err_t){};
  err_t (*receive)(void*, tcp_pcb*, pbuf*, err_t){};
  void (*lost)(void*, err_t){};
  unsigned local_ip{}, acked{};
  u16_t window{24};
  bool closed{};
  std::string sent;
};

namespace fake_lwip {
  inline tcp_pcb listener;
  inline std::uint64_t now{};
} // namespace fake_lwip

inline tcp_pcb* tcp_new_ip_type(int) {
  fake_lwip::listener = {};

  return &fake_lwip::listener;
}

inline err_t tcp_bind(tcp_pcb*, int, int) {
  return ERR_OK;
}

inline tcp_pcb* tcp_listen(tcp_pcb* pcb) {
  return pcb;
}

inline void tcp_arg(tcp_pcb* pcb, void* arg) {
  pcb->arg = arg;
}

inline void tcp_accept(tcp_pcb* pcb, decltype(tcp_pcb::accept) fn) {
  pcb->accept = fn;
}

inline void tcp_recv(tcp_pcb* pcb, decltype(tcp_pcb::receive) fn) {
  pcb->receive = fn;
}

inline void tcp_err(tcp_pcb* pcb, decltype(tcp_pcb::lost) fn) {
  pcb->lost = fn;
}

inline void tcp_abort(tcp_pcb* pcb) {
  pcb->closed = true;
}

inline err_t tcp_close(tcp_pcb* pcb) {
  pcb->closed = true;

  return ERR_OK;
}

inline void tcp_recved(tcp_pcb* pcb, u16_t count) {
  pcb->acked += count;
}

inline u16_t tcp_sndbuf(tcp_pcb* pcb) {
  return pcb->window;
}

inline err_t tcp_write(tcp_pcb* pcb, const char* data, u16_t count, int flags) {
  if (flags != TCP_WRITE_FLAG_COPY || count > pcb->window) {
    return ERR_MEM;
  }

  pcb->sent.append(data, count);

  return ERR_OK;
}

inline err_t tcp_output(tcp_pcb*) {
  return ERR_OK;
}
