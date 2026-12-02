// SPDX-License-Identifier: MIT
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void* tailnet_packet_malloc(size_t size);
void tailnet_packet_free(void* pointer);
void* __wrap_mem_malloc(size_t size);
void* __wrap_mem_calloc(size_t count, size_t size);
#ifdef __cplusplus
}
#endif
