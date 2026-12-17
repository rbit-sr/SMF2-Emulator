// Access to the graphics exported from the original SWF (JPEXS layout):
//
//   <root>/sprites/DefineSprite_<id>_<linkage>/<frame>.png   one PNG per frame
//   <root>/shapes/<id>.svg                                     vector shapes
//   <root>/scripts/DefineSprite_<id>[_<linkage>]/frame_<n>/DoAction.as
//
// JPEXS crops every frame of a sprite to the union of the sprite's bounds, so
// the PNGs lose the clip's registration point (where _x/_y is). It is read
// from the original SWF when there is one (see SwfBounds.h:
// <root>/super-mario-flash-2.swf or the same next to the folder, else any .swf
// in or beside it): exact for every sprite. Without the SWF it is guessed from the shapes
// defined just before the sprite (a sprite's own shapes usually come right
// before it and their SVG transform holds -xMin/-yMin; placement matrices are
// not in the SVGs), trusted only when the shapes' union has exactly the PNG's
// size; otherwise registration() reports it as unknown.
//
// No OpenGL in here: this only reads files.
#pragma once

#include "SwfBounds.h"

#include <filesystem>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace smf2::render {

struct Image {
    int w = 0;
    int h = 0;
    std::vector<unsigned char> rgba; // w * h * 4, top row first
};

struct SpriteInfo {
    int id = 0;
    std::filesystem::path dir;
    bool named = false; // has a linkage name (can be attached by name)
    std::string linkage; // lower case; empty if unnamed
};

// What a frame script does to the playhead, as far as nested animations need:
// stop(), gotoAndPlay(n) and gotoAndStop(n). Anything else is ignored.
struct FrameAction {
    bool stop = false;
    int gotoFrame = 0; // 0: none
};

struct Point {
    int x = 0;
    int y = 0;
};

class SpriteAssets {
public:
    // root is the folder that holds sprites/ and shapes/ (the decompiled SMF2/v2.1/).
    explicit SpriteAssets(const std::filesystem::path& root);

    bool valid() const { return !byName_.empty(); }
    const std::filesystem::path& root() const { return root_; }
    // The SWF the registration points come from; empty if none was found.
    const std::filesystem::path& swf() const { return swf_; }
    // Every DefineSprite id, ascending (a sprite's parts come before it).
    std::span<const int> ids() const { return spriteIds_; }

    // By linkage name (attachMovie name), case-insensitive like AS2.
    const SpriteInfo* find(std::string_view linkage) const;
    // Any sprite, named or not, by its DefineSprite id.
    const SpriteInfo* findById(int id) const;
    // Every sprite without a linkage name: the building blocks of other clips.
    std::span<const SpriteInfo* const> unnamed() const { return unnamed_; }

    // Number of exported frames (1.png .. N.png).
    int frameCount(const SpriteInfo& s) const;

    // Loads <frame>.png (1-based) as RGBA8. False if missing or unreadable.
    bool loadFrame(const SpriteInfo& s, int frame, Image& out) const;

    // Position of the PNGs' top-left corner relative to the clip's
    // registration point, if it can be determined (see the file comment).
    std::optional<Point> registration(const SpriteInfo& s, int pngW, int pngH) const;

    // The playhead actions of frames 1..frames (index 0 is frame 1).
    std::vector<FrameAction> frameActions(const SpriteInfo& s, int frames) const;

private:
    std::filesystem::path root_;
    // The SWF's sprite bounds by DefineSprite id, read once on first use.
    const std::unordered_map<int, SwfBox>& swfBounds() const;

    std::filesystem::path swf_;
    mutable std::once_flag swfRead_;
    mutable std::unordered_map<int, SwfBox> swfBounds_;
    std::unordered_map<std::string, SpriteInfo> byName_; // lower-case linkage
    std::vector<int> spriteIds_;                         // sorted, every DefineSprite
    std::unordered_map<int, SpriteInfo> byId_;
    std::vector<const SpriteInfo*> unnamed_;
};

} // namespace smf2::render
