// Macros de log: Android usa logcat; no host (testes) usa stderr.
#pragma once

#include <cstdio>

#if defined(__ANDROID__)
#include <android/log.h>
#define TUV_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "TexturaUV", __VA_ARGS__)
#define TUV_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "TexturaUV", __VA_ARGS__)
#else
#define TUV_LOGI(...)                 \
  do {                                \
    std::fprintf(stderr, "[I] ");     \
    std::fprintf(stderr, __VA_ARGS__); \
    std::fprintf(stderr, "\n");       \
  } while (0)
#define TUV_LOGE(...)                 \
  do {                                \
    std::fprintf(stderr, "[E] ");     \
    std::fprintf(stderr, __VA_ARGS__); \
    std::fprintf(stderr, "\n");       \
  } while (0)
#endif
