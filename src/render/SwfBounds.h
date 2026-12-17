// The bounds of every sprite in the original SWF, read from the file itself.
//
// Each DefineSprite's display list is replayed (PlaceObject / PlaceObject2 /
// PlaceObject3, RemoveObject, ShowFrame) and the bounds of everything it
// shows, on any frame, are put together through the placement matrices:
// shapes and morph shapes by their declared bounds, text by its bounds and
// text matrix, buttons by their up/over/down records, nested sprites
// recursively the same way. That union is exactly the rectangle JPEXS crops
// every exported frame of the sprite to, so its top-left corner is where the
// PNGs sit relative to the clip's registration point (see SpriteAssets).
//
// No OpenGL in here: this only reads the file. Compressed (CWS) SWFs are
// inflated with stb_image's zlib decoder; LZMA (ZWS) is not supported.
#pragma once

#include <filesystem>
#include <unordered_map>

namespace smf2::render {

// In pixels (twips / 20).
struct SwfBox {
    double x0 = 0;
    double y0 = 0;
    double x1 = 0;
    double y1 = 0;
};

// Every DefineSprite id that shows anything, with the union of its bounds
// over all frames. Empty if the file cannot be read or parsed.
std::unordered_map<int, SwfBox> readSwfSpriteBounds(const std::filesystem::path& swf);

} // namespace smf2::render
