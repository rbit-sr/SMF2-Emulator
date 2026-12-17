#include <windows.h> // before GLFW's native header, which includes it too

#include "editor/Platform.h"

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h> // GLFW_EXPOSE_NATIVE_WIN32 comes from CMakeLists.txt

#include <commdlg.h>
#include <shobjidl.h>

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <iterator>

namespace smf2::editor {

std::optional<std::string> readText(const fs::path& file)
{
    std::ifstream in{file, std::ios::binary};
    if (!in) return std::nullopt;
    const std::string s{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    constexpr std::string_view kSpace = " \t\r\n";
    const size_t a = s.find_first_not_of(kSpace);
    const size_t b = s.find_last_not_of(kSpace);
    return a == std::string::npos ? std::string{} : s.substr(a, b - a + 1);
}

bool writeText(const fs::path& file, std::string_view text)
{
    fs::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out{tmp, std::ios::binary | std::ios::trunc};
        if (!out) return false;
        out << text;
        if (!out) return false;
    }
    std::error_code ec;
    fs::rename(tmp, file, ec);
    if (!ec) return true;
    // Another program may hold the file open: write over it in place.
    fs::remove(tmp, ec);
    std::ofstream out{file, std::ios::binary | std::ios::trunc};
    out << text;
    return static_cast<bool>(out);
}

std::optional<fs::path> fileDialog(GLFWwindow* window, bool save, const fs::path& current)
{
    return fileDialog(window, save, current, L"Level codes (*.txt)\0*.txt\0All files\0*.*\0", L"txt");
}

std::optional<fs::path> fileDialog(GLFWwindow* window, bool save, const fs::path& current, const wchar_t* filter,
                                   const wchar_t* defaultExt)
{
    std::array<wchar_t, MAX_PATH> name{}; // the dialog writes the chosen file here
    const std::wstring start = current.filename().wstring();
    std::ranges::copy_n(start.begin(), static_cast<ptrdiff_t>(std::min(start.size(), name.size() - 1)), name.begin());
    const std::wstring dir = current.empty() ? std::wstring{} : current.parent_path().wstring();
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = glfwGetWin32Window(window);
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = name.data();
    ofn.nMaxFile = static_cast<DWORD>(name.size());
    ofn.lpstrInitialDir = dir.empty() ? nullptr : dir.c_str();
    ofn.lpstrDefExt = defaultExt && *defaultExt ? defaultExt : nullptr;
    ofn.Flags = OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    const BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    if (!ok) return std::nullopt;
    return fs::path{name.data()};
}

std::optional<fs::path> folderDialog(GLFWwindow* window, const fs::path& current)
{
    // The Vista-style dialog is a COM object; GLFW's thread has no apartment yet.
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::optional<fs::path> result;
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        IShellItem* start = nullptr;
        std::error_code ec;
        if (!current.empty() && fs::is_directory(current, ec) &&
            SUCCEEDED(SHCreateItemFromParsingName(fs::absolute(current, ec).wstring().c_str(), nullptr,
                                                  IID_PPV_ARGS(&start)))) {
            dialog->SetFolder(start);
            start->Release();
        }
        IShellItem* chosen = nullptr;
        if (SUCCEEDED(dialog->Show(glfwGetWin32Window(window))) && SUCCEEDED(dialog->GetResult(&chosen))) {
            PWSTR name = nullptr;
            if (SUCCEEDED(chosen->GetDisplayName(SIGDN_FILESYSPATH, &name))) {
                result = fs::path{name};
                CoTaskMemFree(name);
            }
            chosen->Release();
        }
        dialog->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return result;
}

fs::path exeDir()
{
    std::array<wchar_t, MAX_PATH> buf{};
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    return n ? fs::path{std::wstring_view{buf.data(), n}}.parent_path() : fs::path{};
}

bool launch(const fs::path& exe, std::span<const std::wstring> args)
{
    std::wstring cmd = std::format(L"\"{}\"", exe.wstring());
    for (const std::wstring& a : args) std::format_to(std::back_inserter(cmd), L" \"{}\"", a);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.wstring().c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        exe.parent_path().wstring().c_str(), &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

int ask(GLFWwindow* window, std::string_view text, unsigned type)
{
    const std::string message{text}; // MessageBoxA wants it zero-terminated
    return MessageBoxA(glfwGetWin32Window(window), message.c_str(), "SMF2 level editor", type);
}

} // namespace smf2::editor
