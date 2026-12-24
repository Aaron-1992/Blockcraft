#include <cstdio>
#include <cstring>
#include <string>

#include "ui/app.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// Laptops with two graphics chips give programs that export these the fast one.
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
    bc::App app(o);
    if (!app.ok()) {
        const char* text = "Blockcraft needs a graphics card and driver with OpenGL 4.5.";
        std::fprintf(stderr, "%s\n", text);
#ifdef _WIN32
        MessageBoxA(nullptr, text, "Blockcraft", MB_ICONERROR);
#endif
        return 1;
    }
    return app.run();
}
