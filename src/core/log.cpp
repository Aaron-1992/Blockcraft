#include "core/log.h"

#include <chrono>
#include <cstdarg>
#include <mutex>

namespace bc {
namespace {
std::mutex mutex;
std::FILE* file = nullptr;
const auto start = std::chrono::steady_clock::now();
}  // namespace

void openLog(const char* path) {
    std::lock_guard lock(mutex);
    if (file) std::fclose(file);
    file = std::fopen(path, "w");
}

void logf(const char* fmt, ...) {
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    char line[2048];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    std::lock_guard lock(mutex);
    std::fprintf(stderr, "[%8.3f] %s\n", t, line);
    if (file) { std::fprintf(file, "[%8.3f] %s\n", t, line); std::fflush(file); }
}

}  // namespace bc
