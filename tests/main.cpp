#include <chrono>
#include <string_view>

#include "test.h"

// bc_tests [part of a name]
int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // so that a crash does not swallow what came before it
    const std::string_view filter = argc > 1 ? argv[1] : "";
    int run = 0;
    for (const Test& t : tests()) {
        if (std::string_view(t.name).find(filter) == std::string_view::npos) continue;
        const int before = failures();
        const auto start = std::chrono::steady_clock::now();
        t.run();
        std::printf("%s %-40s %6.0f ms\n", failures() == before ? "ok  " : "FAIL", t.name, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        ++run;
    }
    std::printf("%d tests, %d failed checks\n", run, failures());
    return failures() ? 1 : 0;
}
