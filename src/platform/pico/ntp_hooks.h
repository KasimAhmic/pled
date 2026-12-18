#pragma once

#include <stdint.h> // NOLINT(modernize-deprecated-headers): this callback ABI is also compiled as C.

#ifdef __cplusplus
extern "C" {
#endif

void pled_ntp_set_time(uint32_t seconds, uint32_t micros);
void pled_ntp_get_time(uint32_t* seconds, uint32_t* micros);

#ifdef __cplusplus
}
#endif
