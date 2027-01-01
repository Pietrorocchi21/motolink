#pragma once
void vTaskDelay(int ticks);
void vTaskDelete(void* handle);

#ifdef OMNIRIQ_TEST_GNSS_ASYNC
using TaskHandle_t = void*;
constexpr int pdPASS = 1;
int xTaskCreate(void (*entry)(void*), const char*, unsigned, void*, unsigned, void*);
#endif

#if defined(OMNIRIQ_TEST_GNSS_IMU) || defined(OMNIRIQ_TEST_GNSS_ASYNC)
using StackType_t = unsigned char;
unsigned uxTaskGetStackHighWaterMark(void* handle);
#endif
