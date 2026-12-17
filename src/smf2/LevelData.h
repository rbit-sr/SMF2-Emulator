// Level headers: the data the Level_<n> clips pass to _root.Build().
#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace smf2 {

struct LevelData {
    // [bg, music, height, width, pos_x, pos_y, default_mode, default_layer (1 = level), depth]
    std::vector<double> layer1Param;
    std::vector<double> layer2Param; // same layout; empty if there is no second layer
    // [camera type, cam_x, cam_y, cam_w, cam_h]
    std::vector<double> camParam;
    // per entry: [action, x, y, facing]
    std::vector<std::vector<double>> entryParam;
    // per exit: [tile x, tile y, type, target level, target entry]
    std::vector<std::vector<double>> exitParam;
    std::vector<std::vector<int>> layer1; // raw tile ids, [row][column]
    std::vector<std::vector<int>> layer2;
    std::string textBox; // _root.Text_Box, shown by message blocks
    int levelId = -1;    // _root.Level_ID (set by loadLevelFromScripts; -1 = custom level)
    // _root.Switch, when the level sets it (custom levels reset all four
    // switch-palace blocks to their unpressed graphics, 254..257).
    std::optional<std::array<int, 4>> switches;
    // Custom levels: Level_info (name, description, author) and Custom_bg
    // (the two background settings of BG 11; empty if the code has none).
    std::string name, description, author;
    std::array<std::string, 2> customBg;

    bool hasLayer2() const { return !layer2Param.empty(); }
};

// Parses the body of a decompiled Level_<n> DoAction.as.
std::optional<LevelData> parseLevelScript(std::string_view source, std::string* error = nullptr);

// Finds DefineSprite_*_Level_<levelId>/frame_1/DoAction.as under scriptsDir and parses it.
std::optional<LevelData> loadLevelFromScripts(const std::filesystem::path& scriptsDir, int levelId,
                                              std::string* error = nullptr);

// Parses a level code from the level editor ("&name&description&author&
// message&[bg1&bg2&]header,&entrances,&exits,&layer 1,&layer 2,&"), the way
// Editor.Load() and the Custom clip turn it into a level: exits are stamped
// into layer 1 as pipe/door tiles and lead to entries of the same level
// (target level -1).
std::optional<LevelData> parseLevelCode(std::string_view code, std::string* error = nullptr);

// Reads a file holding a level code (surrounding whitespace is ignored).
std::optional<LevelData> loadLevelCodeFile(const std::filesystem::path& file, std::string* error = nullptr);

} // namespace smf2
