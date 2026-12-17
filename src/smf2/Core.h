// Shared primitives for the C++ port of the SMF2 ActionScript 2 game logic.
#pragma once

#include <cmath>
#include <string>
#include <string_view>

namespace smf2 {

// ActionScript 2's int(): ToInt32, i.e. truncation toward zero, so int(-0.5) == 0.
// The original relies on this everywhere, including for negative tile coordinates,
// so do not replace it with floor().
inline int asInt(double v)
{
    if (!std::isfinite(v)) {
        return 0;
    }
    return static_cast<int>(std::trunc(v));
}

// Frames per second in the SWF header: one Game::step() is one frame.
inline constexpr int kFrameRate = 26;

// The Flash stage the game was made for, in pixels. The camera keeps what it
// follows around the centre, so "on screen" tests measure from there.
inline constexpr int kStageWidth = 320;
inline constexpr int kStageHeight = 240;
inline constexpr int kStageCentreX = kStageWidth / 2;
inline constexpr int kStageCentreY = kStageHeight / 2;

// Keyboard state for one frame. The comments give the Flash key codes the game polls.
struct Input {
    bool left = false;    // 37
    bool up = false;      // 38: jump, enter doors and upward pipes
    bool right = false;   // 39
    bool down = false;    // 40: crouch, slide, enter downward pipes, page message boxes
    bool carry = false;   // 88 ('X'): pick up objects
    bool reserve = false; // 32 (space): release the reserve item
};

enum class EventKind {
    Sound,              // name = Flash sound linkage id; id = loops (0 = once)
    SoundStop,          // name = Flash sound linkage id to stop
    Music,              // id = music track, 0 = silence
    Effect,             // name = visual-only clip (Splash, explode3, Combo_point, BG<n>, fades)
    SpawnSprite,        // id = Tyle graphic id of an object this port does not simulate yet
    ScriptedTileInView, // a map cell whose graphic has its own AS script scrolled into view
    MessageBox,         // name = "open" / "page" / "close"
    UnsupportedForm,    // id = Mario form (mode) that has no C++ port; a stand-in is used
    LevelEnded,         // id = static_cast<int>(LevelEnd); details in Game::result()
};

std::string_view toString(EventKind kind);

// Everything the simulation wants the outside world (renderer, audio, a future
// port of the enemy scripts) to know about. Coordinates are in level space.
struct Event {
    EventKind kind;
    std::string name;
    int id = 0;
    double x = 0;
    double y = 0;
    int layer = 0; // 1 = _root.level, 2 = _root.level2, 0 = not layer-specific
};

} // namespace smf2
