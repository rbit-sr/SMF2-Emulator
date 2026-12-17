// What the editor needs from Windows: files, the open/save dialog, message
// boxes and starting smf2_play.
#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

struct GLFWwindow;

namespace smf2::editor {

namespace fs = std::filesystem;

// The file's text without leading and trailing white space; nullopt if it
// cannot be read.
std::optional<std::string> readText(const fs::path& file);
// Writes through a temporary file renamed over the old one, or in place when
// another program holds the file open.
bool writeText(const fs::path& file, std::string_view text);
// The Open (save = false) or Save as dialog for level codes, starting at current.
std::optional<fs::path> fileDialog(GLFWwindow* window, bool save, const fs::path& current);
// The same for other files: filter is pairs of zero-terminated strings (a
// name, then patterns joined by ';'), as in L"Videos (*.mp4)\0*.mp4\0";
// defaultExt is added to a typed name without one (save only; empty: none).
std::optional<fs::path> fileDialog(GLFWwindow* window, bool save, const fs::path& current, const wchar_t* filter,
                                   const wchar_t* defaultExt);
// A Choose folder dialog, starting in current.
std::optional<fs::path> folderDialog(GLFWwindow* window, const fs::path& current);
// The folder of the running executable.
fs::path exeDir();
// Starts exe with args (each quoted) in exe's folder, without waiting.
bool launch(const fs::path& exe, std::span<const std::wstring> args);
// A message box over the window; type is MB_* flags, the result an ID* value.
int ask(GLFWwindow* window, std::string_view text, unsigned type);

} // namespace smf2::editor
