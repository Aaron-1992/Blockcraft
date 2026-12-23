// When the program dies: a note in the log about where it happened, and a message that says where the log is.
#pragma once
#include <filesystem>
#include <string>

namespace bc {

void watchForCrashes(const std::filesystem::path& log);
void showError(const std::string& text);   // a message box where there is one

}  // namespace bc
