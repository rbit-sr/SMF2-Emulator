#include "editor/Palette.h"

#include "smf2/Layer.h"
#include "smf2/TileTables.h"
#include "smf2/Tiles.h"

#include <array>
#include <initializer_list>
#include <span>
#include <utility>

namespace smf2::editor {

std::string_view tileKind(int g)
{
    if (g == 0) return "empty";
    if (smf2::isObjectGraphic(g)) return "object";
    if (isSwitchBlock(g) || isSwitchOutline(g)) return "switch block, starts dotted";
    const int c = g < static_cast<int>(smf2::kGraphicToCollision.size()) ? smf2::kGraphicToCollision[static_cast<size_t>(g)] : 0;
    if (c == 0) return "decoration (no collision)";
    if (c == smf2::kColSolid) return "solid";
    if (c == 2) return "platform (solid from above)";
    if (c == 3) return "coin";
    if (c == 12 || c == smf2::kColLava) return "hazard";
    if ((c >= 4 && c <= 34) || (c >= 37 && c <= 52)) return "slope";
    return "special";
}

namespace {

// The original game's editor palette (DefineSprite_1875): eight pages of 10 x 4
// tile buttons and six pages of objects. The tile pages are copied cell for
// cell (button positions from the SWF, graphics from each frame's Tile_index):
// every terrain is laid out the way its pieces join. The object pages are
// loose arrangements; their themes and reading order are kept.

struct PalettePage {
    std::string_view title;
    std::vector<int> graphics;
};

const std::array kTilePages{std::to_array<PalettePage>({
    {"Items and blocks",
     {56, 57, 58, 59, 60, 61, 68, 262, 263, 264,
      55, 66, 67, 1, 211, 212, 36, 241, 244, 210,
      386, 387, 388, 389, 37, 39, 0, 385, 245, 35}},
    {"Grass ground",
     {242, 2, 70, 8, 10, 15, 13, 4, 6, 71,
      69, 12, 74, 9, 11, 16, 14, 5, 7, 243,
      17, 19, 21, 22, 28, 27, 25, 23, 38, 72,
      18, 20, 76, 75, 78, 79, 26, 24, 40, 73}},
    {"Cave ground",
     {80, 81, 86, 95, 97, 109, 107, 93, 105, 92,
      83, 82, 88, 96, 98, 110, 108, 94, 106, 91,
      99, 101, 103, 104, 116, 115, 113, 111, 84, 89,
      100, 102, 297, 87, 296, 393, 114, 112, 85, 90}},
    {"Rock and sand slopes",
     {44, 29, 32, 42, 200, 202, 208, 206, 198, 204,
      43, 30, 33, 41, 199, 201, 207, 205, 197, 203,
      52, 31, 34, 48, 187, 189, 195, 193, 185, 191,
      51, 49, 45, 47, 188, 190, 196, 194, 186, 192}},
    {"Sand, ice and stone blocks",
     {178, 179, 181, 126, 127, 132, 246, 119, 120, 135,
      180, 209, 182, 128, 129, 133, 247, 122, 121, 136,
      299, 237, 298, 130, 131, 134, -1, 124, 138, 137,
      183, 184, 250, 251, 252, 253, -1, 125, 139, 123}},
    {"Castle, bricks and mushroom ledges",
     {146, 161, 142, 163, 164, 165, 166, 147, 149, 153,
      145, 162, 143, 140, 167, 168, 169, 148, 151, 154,
      144, 157, 158, 141, 118, 214, 177, 150, 152, 155,
      62, 63, 64, 65, 238, 213, 176, 159, 156, 160}},
    {"Pipes",
     {221, 222, 218, 227, 229, 231, -1, 265, 274, -1,
      223, 224, 219, 228, 230, 232, 266, 271, 273, 275,
      225, 226, 220, 233, 234, -1, 267, 268, 272, 276,
      215, 216, 217, 235, 236, -1, -1, 270, 269, -1}},
    {"Fences, ledges and more",
     {394, 398, 395, 281, 280, 282, 283, 285, 284, 289,
      400, 402, 401, 277, 278, 279, 286, 287, 288, 117,
      396, 399, 397, 172, 173, 170, 171, 290, 292, 293,
      403, 404, 405, 406, -1, 174, 175, 291, 294, 295}},
})};

const std::array kObjectPages{std::to_array<PalettePage>({
    {"Koopas, plants and Chucks",
     {308, 314, 316, 307, 321, 322, 323, 301, 324, 325, 330, 309, 315, 317, 312, 313, 327, 328, 311, 332}},
    {"Enemies", {349, 368, 336, 334, 348, 338, 347, 329, 319, 320, 318, 344, 335, 363, 343, 326, 337, 331, 346}},
    {"Water and ghosts", {365, 351, 350, 379, 339, 341, 354, 355, 369, 340, 342, 352, 353, 366}},
    {"Rotating platforms", {302, 345, 356}},
    {"Moving platforms", {357, 364, 358, 367, 360, 362, 359}},
    {"Level parts (goals, keys, cannons, bosses)", {370, 378, 380, 384, 382, 372, 361, 381, 375, 374, 310, 376, 377}},
})};

std::vector<Group> paletteGroups(Renderer& r, std::span<const PalettePage> pages, int cols,
                                 std::initializer_list<std::pair<int, int>> ranges, std::string_view other)
{
    std::vector<Group> groups;
    std::vector<bool> placed(smf2::kLastGraphic + 1, false);
    for (const PalettePage& page : pages) {
        Group gr{std::string{page.title}, {}, cols};
        for (const int g : page.graphics) {
            const bool shown = g == 0 || (g > 0 && r.hasGraphic(g));
            gr.graphics.push_back(shown ? g : -1);
            if (g >= 0) placed[static_cast<size_t>(g)] = true;
        }
        groups.push_back(std::move(gr));
    }
    Group rest{std::string{other}, {}};
    for (const auto& [lo, hi] : ranges)
        for (int g = lo; g <= hi; ++g)
            if (!placed[static_cast<size_t>(g)] && r.hasGraphic(g)) rest.graphics.push_back(g);
    if (!rest.graphics.empty()) groups.push_back(std::move(rest));
    return groups;
}

} // namespace

std::vector<Group> tileGroups(Renderer& r)
{
    return paletteGroups(r, kTilePages, 10, {{1, smf2::kFirstObjectGraphic - 1}, {smf2::kLastObjectGraphic + 1, smf2::kLastGraphic}},
                         "Other tiles (not in the original editor)");
}

std::vector<Group> objectGroups(Renderer& r)
{
    return paletteGroups(r, kObjectPages, 0, {{smf2::kFirstObjectGraphic, smf2::kLastObjectGraphic}},
                         "Other objects (not in the original editor)");
}

} // namespace smf2::editor
