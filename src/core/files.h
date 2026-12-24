#pragma once
#include <filesystem>
#include <optional>
#include <string>

#include "core/codec.h"

namespace bc {

std::optional<Bytes> readFile(const std::filesystem::path& path);
// Writes to a temporary file and renames it, so a crash never leaves half a save behind.
bool writeFile(const std::filesystem::path& path, const uint8_t* data, size_t size);
inline bool writeFile(const std::filesystem::path& path, const Bytes& b) { return writeFile(path, b.data(), b.size()); }

std::filesystem::path executableDir();
std::filesystem::path userDataDir();   // %APPDATA%\Blockcraft, ~/.local/share/blockcraft, ...

}  // namespace bc
