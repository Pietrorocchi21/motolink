#pragma once
#define ESP_LOGE(tag, ...) do { (void)(tag); } while (false)
#if defined(TEST_NAV_LINK) || defined(TEST_SD_NAV)
#include <cstdio>
#define ESP_LOGI(tag, ...) do { (void)(tag); std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } while (false)
#else
#define ESP_LOGI(tag, ...) do { (void)(tag); } while (false)
#endif
