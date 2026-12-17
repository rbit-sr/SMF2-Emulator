// The tile and object palette of the editor's right panel.
#pragma once

#include "editor/Look.h"

#include <string>
#include <string_view>
#include <vector>

namespace smf2::editor {

// A palette section. With cols > 0 it is a fixed grid (row-major, -1 = an
// empty cell) drawn with the cells almost touching, so a terrain's pieces sit
// as they fit together; otherwise the graphics flow to the panel's width.
struct Group {
    std::string title;
    std::vector<int> graphics;
    int cols = 0;
};

// Switch blocks 62..65 (yellow, green, red, blue). Load_map() replaces them by
// the switch-palace state, and a custom level always starts unpressed, so they
// load as their dotted outlines 254..257 and turn solid only when the level's
// switch-palace block (object 374) is pressed.
inline constexpr int kFirstSwitchBlock = 62;
inline constexpr int kLastSwitchBlock = 65;
inline constexpr int kFirstSwitchOutline = 254;
inline constexpr int kSwitchColours = kLastSwitchBlock - kFirstSwitchBlock + 1;
inline constexpr bool isSwitchBlock(int g) { return g >= kFirstSwitchBlock && g <= kLastSwitchBlock; }
// The outlines themselves (254..257) load as they are, so in a custom level
// they behave exactly like 62..65.
inline constexpr bool isSwitchOutline(int g) { return g >= kFirstSwitchOutline && g < kFirstSwitchOutline + kSwitchColours; }
// The graphic a cell shows when the level starts.
inline constexpr int shownAtStart(int g) { return isSwitchBlock(g) ? g - kFirstSwitchBlock + kFirstSwitchOutline : g; }
// The graphic a cell has once the switch-palace block is pressed.
inline constexpr int shownWhenPressed(int g) { return isSwitchOutline(g) ? g - kFirstSwitchOutline + kFirstSwitchBlock : g; }

// What a map graphic is, in words ("solid", "slope", "object", ...).
std::string_view tileKind(int g);

// The palette sections: the original editor's pages, then the graphics they
// leave out. -1 marks an empty cell (or a graphic without a picture).
std::vector<Group> tileGroups(Renderer& r);
std::vector<Group> objectGroups(Renderer& r);

} // namespace smf2::editor
