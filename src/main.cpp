#include <cstdio>
#include <string>

#include "core/files.h"
#include "core/log.h"
#include "platform/crash.h"
#include "ui/app.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// Laptops with two graphics chips: programs that export these get the fast one.
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main(int argc, char** argv) {
    bc::StartOptions o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* next = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--headless") o.headless = true;
        else if (a == "--verbose") o.verbose = true;
        else if (a == "--script") { o.script = next; ++i; }
        else if (a == "--size") { std::sscanf(next, "%dx%d", &o.width, &o.height); ++i; }
        else {
            std::printf("Blockcraft [--size 1280x720] [--script FILE [--headless]] [--verbose]\n");
            return a == "--help" ? 0 : 2;
        }
    }
    const auto log = bc::userDataDir() / "log.txt";
    bc::openLog(log);
    bc::watchForCrashes(log);
    bc::App app(o);
    if (!app.problem().empty()) {
        bc::showError(app.problem());
        return 1;
    }
    return app.run();
}
