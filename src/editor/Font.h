// Text for the editor's interface: the printable ASCII characters of a
// Windows font, rasterized with GDI into a texture at startup.
#pragma once

#include "editor/Look.h"

#include <array>
#include <string_view>

namespace smf2::editor {

class Font {
public:
    // Renders the font face at px pixels (weight: 400 normal, 700 bold, 900
    // black) into an atlas and registers it with the renderer. False if GDI
    // could not make the bitmap.
    bool build(Renderer& r, int px, const wchar_t* face, int weight = 400);

    int lineHeight() const { return lineH_; }
    float width(std::string_view s) const;
    // Top-left at (x, y).
    void draw(Renderer& r, float x, float y, std::string_view s, Rgba c) const;

private:
    // The characters in the atlas: ' ' (32) to '~' (126).
    static constexpr int kFirstChar = 32;
    static constexpr int kCharCount = 127 - kFirstChar;

    struct Glyph {
        int x = 0, y = 0, w = 0;
    };
    const Glyph& glyph(char c) const; // '?' for characters outside the atlas

    std::array<Glyph, kCharCount> glyphs_{};
    int lineH_ = 16;
    unsigned tex_ = 0;
    int texture_ = 0, texW_ = 1, texH_ = 1;
};

} // namespace smf2::editor
