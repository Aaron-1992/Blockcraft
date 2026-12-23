#pragma once
#include <cstdio>

namespace bc {
// Goes to stderr and to the log file opened with openLog().
#if defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
void logf(const char* fmt, ...);
void openLog(const char* path);
}  // namespace bc
