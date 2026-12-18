#pragma once

#ifdef ESP_PLATFORM
#include <esp_log.h>
#define APP_LOGI ESP_LOGI
#define APP_LOGW ESP_LOGW
#define APP_LOGE ESP_LOGE
#else
#include <cstdio>
#ifdef __EMSCRIPTEN__
#define APP_LOGI(tag, format, ...) std::printf("[%s] " format "\n", tag, ##__VA_ARGS__)
#else
#define APP_LOGI(tag, format, ...) std::fprintf(stderr, "[%s] " format "\n", tag, ##__VA_ARGS__)
#endif
#define APP_LOGW(tag, format, ...) std::fprintf(stderr, "[%s] warning: " format "\n", tag, ##__VA_ARGS__)
#define APP_LOGE(tag, format, ...) std::fprintf(stderr, "[%s] error: " format "\n", tag, ##__VA_ARGS__)
#endif
