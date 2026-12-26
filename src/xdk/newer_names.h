#pragma once
// What the newer SDK's sound files (src/audio, src/xdk) call that the SDK this port builds with does not have yet.
// CMakeLists.txt includes it before each of them, so the files stay as they are in that SDK
#include <chrono>
#include <cstdint>

#include "core/log.h"

#ifndef LOGR_FIRST
#define LOGR_FIRST(n, ...)                                                       \
    do {                                                                         \
        static std::atomic<int> _c{0};                                           \
        if (_c.fetch_add(1, std::memory_order_relaxed) < (n)) LOGR(__VA_ARGS__); \
    } while (0)
#endif

namespace kernel {

inline int64_t GuestNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace kernel
