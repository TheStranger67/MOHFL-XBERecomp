#pragma once
// where the sound capture (F4, src/xdk/sound_capture.cpp) goes; the newer SDK's file of this name has F3's part as well
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <string>

#include "app/app.h"
#include "core/diag.h"

namespace gpu {

// a capture's folder, named by the time
inline std::filesystem::path CaptureFolder(const std::string& prefix = "") {
    SYSTEMTIME t;
    GetLocalTime(&t);
    char stamp[32];
    std::snprintf(stamp, sizeof(stamp), "%02u%02u%02u", t.wHour, t.wMinute, t.wSecond);
    std::error_code ec;
    return std::filesystem::weakly_canonical(app::ExeDir() / diag::CaptureDir() / (prefix + stamp), ec);
}

// the calling thread and the return addresses on its stack: not kept here
inline void (*g_print_callers)(std::FILE* out) = nullptr;

}  // namespace gpu
