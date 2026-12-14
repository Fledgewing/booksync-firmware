// SPDX-License-Identifier: MIT
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/pbuf.h>
#include <stdint.h>

void tailnet_log_emit(const char* format, ...);

// wlanif_input's default zero-copy path lets TCP OOSEQ retain Wi-Fi driver
// buffers. The pinned SDK permits four OOSEQ pbufs, exhausting our four RX
// buffers: the missing segment then cannot arrive. This is the SDK's
// CONFIG_LWIP_L2_TO_L3_COPY ownership boundary, applied to its prebuilt library.
// lwIP owns each independent packet until pbuf_free; stack/static storage
// cannot outlive this callback. PBUF_RAM uses the existing software-packet
// allocator (strict PSRAM on Pro, internal on C3), never the DMA allocator.
struct pbuf* __wrap_esp_pbuf_allocate(esp_netif_t* netif, void* buffer, size_t len, void* l2_buffer) {
  if (!buffer || len > UINT16_MAX) {
    tailnet_log_emit("E tailnet: invalid Wi-Fi software packet length\n");
    return NULL;
  }
  struct pbuf* packet = pbuf_alloc(PBUF_RAW, (u16_t)len, PBUF_RAM);
  if (!packet) {
    tailnet_log_emit("E tailnet: Wi-Fi software packet allocation refused\n");
    // wlanif_input frees l2_buffer when this callback returns NULL.
    return NULL;
  }
  if (pbuf_take(packet, buffer, (u16_t)len) != ERR_OK) {
    pbuf_free(packet);
    tailnet_log_emit("E tailnet: Wi-Fi software packet copy refused\n");
    return NULL;
  }
  esp_netif_free_rx_buffer(netif, l2_buffer);
  return packet;
}
