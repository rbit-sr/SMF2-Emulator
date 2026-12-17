#include <windows.h> // NOMINMAX comes from CMakeLists.txt

#include "editor/Font.h"

#include <GL/glew.h>

#include <cmath>
#include <vector>

namespace smf2::editor {

bool Font::build(Renderer& r, int px, const wchar_t* face, int weight)
{
    constexpr int W = 512;
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    HGDIOBJ oldFont = SelectObject(dc, font);
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    lineH_ = tm.tmHeight;

    // Where each character goes, in rows of W pixels; the atlas is as tall as
    // that takes (a power of two).
    int x = 4, y = 0; // (0, 0) stays free: it is made white below
    for (int ch = kFirstChar; ch < kFirstChar + kCharCount; ++ch) {
        const wchar_t c = static_cast<wchar_t>(ch);
        SIZE sz{};
        GetTextExtentPoint32W(dc, &c, 1, &sz);
        if (x + sz.cx + 2 > W) {
            x = 0;
            y += lineH_ + 2;
        }
        glyphs_[static_cast<size_t>(ch - kFirstChar)] = {x, y, static_cast<int>(sz.cx)};
        x += sz.cx + 2;
    }
    int H = 64;
    while (H < y + lineH_) H *= 2;

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H; // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) {
        SelectObject(dc, oldFont);
        DeleteObject(font);
        DeleteDC(dc);
        return false;
    }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkMode(dc, TRANSPARENT);
    for (int ch = kFirstChar; ch < kFirstChar + kCharCount; ++ch) {
        const wchar_t c = static_cast<wchar_t>(ch);
        const Glyph& g = glyphs_[static_cast<size_t>(ch - kFirstChar)];
        TextOutW(dc, g.x, g.y, &c, 1);
    }
    GdiFlush();
    std::vector<unsigned char> rgba(static_cast<size_t>(W) * H * 4, 255);
    const auto* src = static_cast<const unsigned char*>(bits);
    for (size_t i = 0; i < static_cast<size_t>(W) * H; ++i) rgba[i * 4 + 3] = src[i * 4 + 1]; // coverage
    rgba[3] = 255;                                                                         // the white texel
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBmp);
    DeleteObject(font);
    DeleteObject(bmp);
    DeleteDC(dc);

    glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    texture_ = r.addTexture(tex_);
    texW_ = W;
    texH_ = H;
    return true;
}

float Font::width(std::string_view s) const
{
    float w = 0;
    for (const char c : s) w += static_cast<float>(glyph(c).w);
    return w;
}

void Font::draw(Renderer& r, float x, float y, std::string_view s, Rgba c) const
{
    x = std::round(x);
    y = std::round(y);
    for (const char ch : s) {
        const Glyph& g = glyph(ch);
        if (ch != ' ')
            r.textured(texture_, x, y, static_cast<float>(g.w), static_cast<float>(lineH_),
                       static_cast<float>(g.x) / texW_, static_cast<float>(g.y) / texH_,
                       static_cast<float>(g.x + g.w) / texW_, static_cast<float>(g.y + lineH_) / texH_, c);
        x += static_cast<float>(g.w);
    }
}

const Font::Glyph& Font::glyph(char c) const
{
    const int i = static_cast<unsigned char>(c) - kFirstChar;
    return glyphs_[static_cast<size_t>(i >= 0 && i < kCharCount ? i : '?' - kFirstChar)];
}

} // namespace smf2::editor
