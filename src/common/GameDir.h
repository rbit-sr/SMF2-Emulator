// Where the decompiled game is. The folder that holds it (scripts/, sprites/,
// shapes/, sounds/ and the SWF) may be given itself, or the folder above it
// with one folder per version (SMF2/v2.1/): then the highest version is used.
#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace smf2 {

// Whether dir holds the game: a scripts or sprites folder.
inline bool isGameDir(const std::filesystem::path& dir)
{
    std::error_code ec;
    return std::filesystem::is_directory(dir / "scripts", ec) || std::filesystem::is_directory(dir / "sprites", ec);
}

// The numbers in a folder name, in order ("v2.1" -> 2, 1), to sort versions by.
inline std::vector<long long> versionOf(const std::string& name)
{
    std::vector<long long> parts;
    for (size_t i = 0; i < name.size();) {
        if (!std::isdigit(static_cast<unsigned char>(name[i]))) {
            ++i;
            continue;
        }
        long long n = 0;
        for (; i < name.size() && std::isdigit(static_cast<unsigned char>(name[i])); ++i) n = n * 10 + (name[i] - '0');
        parts.push_back(n);
    }
    return parts;
}

// dir if it holds the game, else the subfolder of dir that does with the
// highest version in its name (v2.1 over v2.0, v10 over v9); dir if none does.
inline std::filesystem::path findGameDir(const std::filesystem::path& dir)
{
    if (isGameDir(dir)) return dir;
    std::vector<std::pair<std::vector<long long>, std::filesystem::path>> versions;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator{dir, ec}) {
        if (entry.is_directory(ec) && isGameDir(entry.path()))
            versions.emplace_back(versionOf(entry.path().filename().string()), entry.path());
    }
    if (versions.empty()) return dir;
    return std::ranges::max(versions).second;
}

// A scripts folder given as itself, or as a game folder (or a folder of
// versions): the scripts folder in it.
inline std::filesystem::path findScriptsDir(const std::filesystem::path& dir)
{
    const std::filesystem::path scripts = findGameDir(dir) / "scripts";
    std::error_code ec;
    return std::filesystem::is_directory(scripts, ec) ? scripts : dir;
}

} // namespace smf2
