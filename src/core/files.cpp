#include "core/files.h"

#include <cstdlib>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace bc {
namespace fs = std::filesystem;

std::optional<Bytes> readFile(const fs::path& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return std::nullopt;
    Bytes b(size_t(f.tellg()));
    f.seekg(0);
    f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
    if (!f) return std::nullopt;
    return b;
}

bool writeFile(const fs::path& path, const uint8_t* data, size_t size) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(reinterpret_cast<const char*>(data), std::streamsize(size));
        if (!f) return false;
    }
    fs::rename(tmp, path, ec);
    return !ec;
}

std::string utf8(const fs::path& path) { const std::u8string s = path.u8string(); return {s.begin(), s.end()}; }

fs::path executableDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return fs::path(std::wstring(buf, n)).parent_path();
#else
    std::error_code ec;
    const fs::path p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::current_path() : p.parent_path();
#endif
}

fs::path userDataDir() {
    if (const char* over = std::getenv("BLOCKCRAFT_HOME")) return over;
#ifdef _WIN32
    if (const wchar_t* appdata = _wgetenv(L"APPDATA")) return fs::path(appdata) / "Blockcraft";
    return executableDir() / "userdata";
#else
    if (const char* xdg = std::getenv("XDG_DATA_HOME")) return fs::path(xdg) / "blockcraft";
    if (const char* home = std::getenv("HOME")) return fs::path(home) / ".local/share/blockcraft";
    return executableDir() / "userdata";
#endif
}

}  // namespace bc
