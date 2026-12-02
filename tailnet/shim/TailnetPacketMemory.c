// SPDX-License-Identifier: MIT
#include "TailnetPacketMemory.h"
#include <esp_heap_caps.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void tailnet_log_emit(const char* format, ...);
// Runtime-sized CPU packet copies are owned/freed by lwIP, MicroLink or
// NetworkClient. They cannot use a caller stack or shared static storage:
// several queues retain independent packets (up to the 4096-byte DERP cap).
// Wi-Fi DMA buffers and all task stacks keep their existing internal domain.
void* tailnet_packet_malloc(size_t size) {
#if FREEINK_FB_PSRAM
  // Strict external allocation: failure must not consume the internal DMA reserve.
  void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  void* p = malloc(size);
#endif
  if (!p && size) tailnet_log_emit("E tailnet: software packet allocation refused (%u bytes)\n", (unsigned)size);
  return p;
}
void tailnet_packet_free(void* pointer) { heap_caps_free(pointer); }
void* __wrap_mem_malloc(size_t size) { return tailnet_packet_malloc(size); }
void* __wrap_mem_calloc(size_t count, size_t size) {
  if (size && count > SIZE_MAX / size) {
    tailnet_log_emit("E tailnet: software packet allocation overflow\n");
    return NULL;
  }
  void* p = tailnet_packet_malloc(count * size);
  if (p) memset(p, 0, count * size);
  return p;
}
