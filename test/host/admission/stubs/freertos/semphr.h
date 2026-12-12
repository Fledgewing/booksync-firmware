#pragma once
#include <mutex>

#include "FreeRTOS.h"
// Host stand-in for a statically allocated FreeRTOS mutex: the storage owns a
// real std::mutex so arena locking still serialises on the host.
struct StaticSemaphore_t { std::mutex mutex; };
using SemaphoreHandle_t = StaticSemaphore_t*;
inline SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t* storage) { return storage; }
inline int xSemaphoreTake(SemaphoreHandle_t handle, uint32_t) {
  handle->mutex.lock();
  return pdTRUE;
}
inline int xSemaphoreGive(SemaphoreHandle_t handle) {
  handle->mutex.unlock();
  return pdTRUE;
}
