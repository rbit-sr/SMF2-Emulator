// Trails: where Mario, the enemies and the moving platforms go.
//
// The level as it is in the editor runs in the background (no keyboard, only
// the held input of the Hold setting, as smf2_play --hold plays it)
// and every frame records where each of them is.
#pragma once

#include "smf2/Core.h"

#include <string>
#include <vector>

namespace smf2::editor {

struct Trail {
    enum Kind : unsigned char { Mario, Enemy, Platform };
    Kind kind = Mario;
    struct Box {
        float x, y, w, h; // the hitbox, level pixels
    };
    int start = 0;                        // frame of boxes[0]
    std::vector<Box> boxes;               // one per frame
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0; // bounds of all the boxes
    int end() const { return start + static_cast<int>(boxes.size()) - 1; }
};

struct TrailMark {
    int frame;
    float x, y;
    bool death; // else a hit that made Mario smaller
};

struct TrailRun {
    std::string code; // what ran
    smf2::Input hold; // the keys held
    int suit = 1, maxFrames = 0;
    int entrance = 0; // where Mario started
    int frames = 0;   // how long it went on
    std::string end;  // how it ended
    std::vector<Trail> trails;
    std::vector<TrailMark> marks;
};

// Runs the level code from entrance with hold held for up to maxFrames frames
// and records the trails. Following an exit to another entrance of the same
// level keeps going; anything else ends the run.
TrailRun simulateTrails(std::string code, smf2::Input hold, int suit, int maxFrames, int entrance);

} // namespace smf2::editor
