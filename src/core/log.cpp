#include "core/log.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <thread>

namespace bc {
namespace {
std::mutex mutex;
std::FILE* file = nullptr;
const auto start = std::chrono::steady_clock::now();
}  // namespace

void openLog(const std::filesystem::path& path) {
    {
        std::lock_guard lock(mutex);
        if (file) std::fclose(file);
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        std::filesystem::path before = path;
        before += ".old";
        std::filesystem::rename(path, before, ec);
#ifdef _WIN32
        file = _wfopen(path.c_str(), L"w");
#else
        file = std::fopen(path.c_str(), "w");
#endif
    }
    logf("Blockcraft %s, commit %s, %u processor threads", BC_VERSION, BC_COMMIT, std::thread::hardware_concurrency());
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
