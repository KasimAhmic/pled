#pragma once

#include <lwip/arch.h>

struct pbuf {
  pbuf* next{};
  const void* payload{};
  u16_t len{}, tot_len{};
  bool released{};
};

inline void pbuf_free(pbuf* packet) {
  while (packet) {
    packet->released = true;
    packet           = packet->next;
  }
}
