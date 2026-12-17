// A level code exactly as the level editor writes it, for editing and writing
// back. LevelData (LevelData.h) is the level as the game builds it from the
// code, which loses things (exits are stamped into layer 1); this keeps every
// field, so parse -> toString gives the same level.
//
//   &name&description&author&message&[bg1&bg2&]header,&entrances,&exits,&layer 1,&layer 2,&
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace smf2 {

struct LevelCode {
    std::string name, description, author;
    std::string message; // shown by message blocks
    // Custom_bg: the two settings of background 11, if the code has them.
    bool hasCustomBg = false;
    std::array<std::string, 2> customBg;

    // The 14 header values (more are kept as they are):
    //   [0] background  [1] music  [2] default mode  [3] width px  [4] height px
    //   [5] [6] unused  [7] layer 1 depth  [8] layer 2 width px  [9] layer 2 height px
    //   [10] [11] layer 2 x / y px  [12] layer 2 depth  [13] default layer
    std::vector<double> header;
    // Entrances: [action, x px, y px, facing]; entrance 0 is where Mario starts.
    std::vector<std::array<double, 4>> entrances;
    // Exits: [tile x, tile y, kind, target entrance]; kinds 1, 2 doors,
    // 3..6 pipes going down, up, left, right.
    std::vector<std::array<double, 4>> exits;

    // Both layers, row-major graphic ids (0 empty; 1..299 and 384..406 tiles,
    // 300..383 objects; -1 = a blank or missing value in the code).
    int width = 0, height = 0; // layer 1, in tiles (from header [3] / [4])
    std::vector<int> layer1;
    int width2 = 0, height2 = 0; // layer 2 (header [8] / [9])
    std::vector<int> layer2;

    std::vector<int>& layer(int n) { return n == 2 ? layer2 : layer1; }
    const std::vector<int>& layer(int n) const { return n == 2 ? layer2 : layer1; }
    int layerWidth(int n) const { return n == 2 ? width2 : width; }
    int layerHeight(int n) const { return n == 2 ? height2 : height; }
    // -1 outside the layer.
    int at(int n, int col, int row) const;
    void set(int n, int col, int row, int graphic);
    // Changes a layer's size in tiles, keeping what is at the top-left (new
    // cells are empty), and updates the header to match: extend() at the
    // right and bottom.
    void resize(int n, int cols, int rows);
    // Adds (> 0) or cuts (< 0) columns and rows at each side of layer n; new
    // cells are empty, and the layer keeps at least 1 x 1 cells. What stays
    // stays where it is in the level:
    //   layer 1: the entrances and exits move with its cells, and layer 2's
    //            offset too (it is placed relative to layer 1's corner);
    //   layer 2: its offset changes by what is added or cut at the left / top.
    // Entrances that were cut off move to the nearest edge; exits that were
    // cut off are removed.
    void extend(int n, int left, int top, int right, int bottom);
};

std::optional<LevelCode> parseLevelCodeExact(std::string_view code, std::string* error = nullptr);
std::string toString(const LevelCode& level);
// An empty level: cols x rows tiles on layer 1 (and the same empty layer 2),
// a solid floor along the bottom and Mario starting on it near the left.
LevelCode newLevelCode(int cols, int rows);

} // namespace smf2
