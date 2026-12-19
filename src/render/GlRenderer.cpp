#include "GlRenderer.h"

#include "smf2/Blocks.h"
#include "smf2/Core.h"
#include "smf2/Game.h"
#include "smf2/Layer.h"
#include "smf2/Mario.h"

#include <GL/glew.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace smf2::render {

namespace {

constexpr float T = static_cast<float>(kTileSize);
constexpr int kPageSize = 2048;              // atlas page, RGBA8 (16 MiB)
constexpr float kWhite = 0.5f / kPageSize;   // centre of the white texel at (0, 0)
constexpr int kFirstObjectGraphic = 300;     // Tyle300+ are objects with scripts

constexpr std::string_view kVertexShader = R"(#version 330 core
layout(location = 0) in vec2 aPos;   // stage pixels, origin top-left
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
uniform vec4 uProj; // pixels to clip space: x * uProj.x + uProj.z, y * uProj.y + uProj.w
out vec2 vUV;
out vec4 vColor;
void main() {
    gl_Position = vec4(aPos.x * uProj.x + uProj.z, aPos.y * uProj.y + uProj.w, 0.0, 1.0);
    vUV = aUV;
    vColor = aColor;
}
)";

// uColorMatrix / uColorOffset: a Flash ColorMatrixFilter on the texel
// (identity and 0 unless a clip has one), before the vertex colour (_alpha).
constexpr std::string_view kFragmentShader = R"(#version 330 core
uniform sampler2D uTex;
uniform mat4 uColorMatrix;
uniform vec4 uColorOffset;
in vec2 vUV;
in vec4 vColor;
out vec4 fragColor;
void main()
{
    vec4 t = texture(uTex, vUV);
    t = clamp(uColorMatrix * t + uColorOffset, 0.0, 1.0);
    fragColor = t * vColor;
}
)";

// Sets the colour matrix uniforms: filter = a kStarFilters index, -1 identity.
void setColorFilter(int matrixUniform, int offsetUniform, int filter)
{
    std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; // row-major
    std::array<float, 4> off{};
    if (filter >= 0 && filter < static_cast<int>(smf2::kStarFilters.size())) {
        const auto& f = smf2::kStarFilters[static_cast<size_t>(filter)];
        // Flash's rows are 4 factors and an offset; the matrix takes the factors.
        for (size_t r = 0; r < 4; ++r) {
            std::ranges::copy_n(f.begin() + static_cast<ptrdiff_t>(r * 5), 4, m.begin() + static_cast<ptrdiff_t>(r * 4));
            off[r] = f[r * 5 + 4] / 255.0f;
        }
    }
    glUniformMatrix4fv(matrixUniform, 1, GL_TRUE, m.data());
    glUniform4f(offsetUniform, off[0], off[1], off[2], off[3]);
}

GLuint compile(GLenum type, std::string_view src)
{
    const GLuint s = glCreateShader(type);
    const GLchar* text = src.data();
    const auto length = static_cast<GLint>(src.size());
    glShaderSource(s, 1, &text, &length);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        std::array<char, 1024> log{};
        GLsizei written = 0;
        glGetShaderInfoLog(s, static_cast<GLsizei>(log.size()), &written, log.data());
        glDeleteShader(s);
        throw std::runtime_error{std::format("shader compile failed: {}", std::string_view{log.data(), static_cast<size_t>(written)})};
    }
    return s;
}

std::string lower(std::string_view s)
{
    std::string out{s};
    std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

// The surface of a sloped tile as a straight line y = a + b * x inside the
// tile (x, y in 0..20 from its top-left). Floor slopes are solid below the
// line, ceiling slopes above it. Mirrors the constants in smf2core's Tiles.cpp
// (floorSlope / steepSlope / ceilingSlope); the int() truncations are left out.
struct Slope {
    bool ceiling;
    float a;
    float b;
};

bool slopeFor(int id, Slope& s)
{
    auto floorDesc = [&](float k, float off) { s = {false, 19 + off, -1 / k}; };
    auto floorAsc = [&](float k, float off) { s = {false, off, 1 / k}; };
    switch (id) {
    case 4: case 37: floorDesc(1, 0); return true;
    case 5: case 38: floorDesc(1, -20); return true;
    case 6: case 39: floorAsc(1, 0); return true;
    case 7: case 40: floorAsc(1, -20); return true;
    case 8: floorDesc(2, 0); return true;
    case 9: floorDesc(2, -20); return true;
    case 10: floorDesc(2, -10); return true;
    case 11: floorDesc(2, -30); return true;
    case 13: floorAsc(2, 10); return true;
    case 14: floorAsc(2, -10); return true;
    case 15: floorAsc(2, 0); return true;
    case 16: floorAsc(2, -20); return true;
    case 17: floorDesc(4, 0); return true;
    case 18: floorDesc(4, -20); return true;
    case 19: floorDesc(4, -5); return true;
    case 20: floorDesc(4, -25); return true;
    case 21: floorDesc(4, -10); return true;
    case 22: floorDesc(4, -15); return true;
    case 23: floorAsc(4, 15); return true;
    case 24: floorAsc(4, -5); return true;
    case 25: floorAsc(4, 10); return true;
    case 26: floorAsc(4, -10); return true;
    case 27: floorAsc(4, 5); return true;
    case 28: floorAsc(4, 0); return true;
    // steep: offset = (19 - rel) * 2 or rel * 2
    case 29: s = {false, 38, -2}; return true;
    case 30: s = {false, 18, -2}; return true;
    case 31: s = {false, -2, -2}; return true;
    case 32: s = {false, 0, 2}; return true;
    case 33: s = {false, -20, 2}; return true;
    case 34: s = {false, -40, 2}; return true;
    // ceilings: A = 20 - r, B = r, C = 20 - r/2, D = r/2, plus offset
    case 41: s = {true, 20, -1}; return true;
    case 42: s = {true, 40, -1}; return true;
    case 43: s = {true, 1, 1}; return true;
    case 44: s = {true, 21, 1}; return true;
    case 45: s = {true, 20, -0.5f}; return true;
    case 46: s = {true, 40, -0.5f}; return true;
    case 47: s = {true, 10, -0.5f}; return true;
    case 48: s = {true, 30, -0.5f}; return true;
    case 49: s = {true, 11, 0.5f}; return true;
    case 50: s = {true, 31, 0.5f}; return true;
    case 51: s = {true, 1, 0.5f}; return true;
    case 52: s = {true, 21, 0.5f}; return true;
    default: return false;
    }
}

constexpr std::array kGround{0.55f, 0.36f, 0.20f};

} // namespace

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

GlRenderer::GlRenderer(const std::filesystem::path& assetsDir, const std::filesystem::path& cacheFile)
    : assets_{assetsDir}
{
    const GLuint vs = compile(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fs = compile(GL_FRAGMENT_SHADER, kFragmentShader);
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        glDeleteProgram(program_);
        throw std::runtime_error{"shader link failed"};
    }
    glUseProgram(program_);
    glUniform1i(glGetUniformLocation(program_, "uTex"), 0);
    projUniform_ = glGetUniformLocation(program_, "uProj");
    colorMatrixUniform_ = glGetUniformLocation(program_, "uColorMatrix");
    colorOffsetUniform_ = glGetUniformLocation(program_, "uColorOffset");
    setColorFilter(colorMatrixUniform_, colorOffsetUniform_, -1);
    glUseProgram(0);

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, u)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, c)));
    glBindVertexArray(0);

    buildAtlas(cacheFile); // every page has the white texel flat shapes use at (0, 0)
    verts_.reserve(16384);
}

GlRenderer::~GlRenderer()
{
    for (const Page& p : pages_) glDeleteTextures(1, &p.tex);
    glDeleteBuffers(1, &vbo_);
    glDeleteVertexArrays(1, &vao_);
    glDeleteProgram(program_);
}

// ---------------------------------------------------------------------------
// Atlas
// ---------------------------------------------------------------------------

namespace {

// The image cropped to its visible pixels (fully transparent pixels zeroed),
// with where the crop was in the original.
Image cropToPixels(const Image& img, int& x0, int& y0)
{
    int x1 = -1, y1 = -1;
    x0 = img.w;
    y0 = img.h;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
            if (img.rgba[(static_cast<size_t>(y) * img.w + x) * 4 + 3] != 0) {
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
            }
    Image out;
    if (x1 < 0) return out;
    out.w = x1 - x0 + 1;
    out.h = y1 - y0 + 1;
    out.rgba.resize(static_cast<size_t>(out.w) * out.h * 4);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const unsigned char* p = &img.rgba[(static_cast<size_t>(y + y0) * img.w + (x + x0)) * 4];
            unsigned char* q = &out.rgba[(static_cast<size_t>(y) * out.w + x) * 4];
            if (p[3] != 0) std::ranges::copy_n(p, 4, q); // else stays 0
        }
    return out;
}

Image mirror(const Image& img)
{
    Image out = img;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
            std::ranges::copy_n(&img.rgba[(static_cast<size_t>(y) * img.w + x) * 4], 4,
                        &out.rgba[(static_cast<size_t>(y) * img.w + (img.w - 1 - x)) * 4]);
    return out;
}

std::uint64_t hashImage(const Image& img)
{
    std::uint64_t h = 1469598103934665603ULL; // FNV-1a
    auto mix = [&h](unsigned char b) { h = (h ^ b) * 1099511628211ULL; };
    for (const int v : {img.w, img.h})
        for (int i = 0; i < 4; ++i) mix(static_cast<unsigned char>(v >> (8 * i)));
    for (const unsigned char b : img.rgba) mix(b);
    return h;
}

bool sameImage(const Image& a, const Image& b) { return a.w == b.w && a.h == b.h && a.rgba == b.rgba; }

// The box (x0, y0, x1, y1, inclusive) of the pixels where two images of the
// same size differ; nullopt if they are the same.
std::optional<std::array<int, 4>> diffBox(const Image& a, const Image& b)
{
    std::array<int, 4> box{a.w, a.h, -1, -1};
    for (int y = 0; y < a.h; ++y)
        for (int x = 0; x < a.w; ++x) {
            const size_t i = (static_cast<size_t>(y) * a.w + x) * 4;
            if (!std::equal(&a.rgba[i], &a.rgba[i] + 4, &b.rgba[i])) {
                box[0] = std::min(box[0], x);
                box[1] = std::min(box[1], y);
                box[2] = std::max(box[2], x);
                box[3] = std::max(box[3], y);
            }
        }
    if (box[2] < 0) return std::nullopt;
    return box;
}

// Whether `top` drawn over `base` at (ox, oy) gives `want` there (the rest of
// want is base's already). Straight alpha; a little slack for rounding.
bool composesTo(const Image& base, const Image& top, int ox, int oy, const Image& want)
{
    for (int y = 0; y < top.h; ++y)
        for (int x = 0; x < top.w; ++x) {
            const unsigned char* t = &top.rgba[(static_cast<size_t>(y) * top.w + x) * 4];
            const size_t i = (static_cast<size_t>(y + oy) * base.w + (x + ox)) * 4;
            const unsigned char* b = &base.rgba[i];
            const unsigned char* w = &want.rgba[i];
            const double ta = t[3] / 255.0, ba = b[3] / 255.0;
            const double oa = ta + ba * (1 - ta);
            if (std::abs(oa * 255 - w[3]) > 2) return false;
            if (oa <= 0) continue;
            for (int c = 0; c < 3; ++c) {
                const double v = (t[c] * ta + b[c] * ba * (1 - ta)) / oa;
                if (std::abs(v - w[c]) > 3) return false;
            }
        }
    return true;
}

} // namespace

int GlRenderer::newPage()
{
    Page p;
    glGenTextures(1, &p.tex);
    glBindTexture(GL_TEXTURE_2D, p.tex);
    std::vector<unsigned char> px(static_cast<size_t>(kPageSize) * kPageSize * 4, 0);
    std::ranges::fill_n(px.begin(), 4, static_cast<unsigned char>(255)); // the white texel at (0, 0)
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    // While the atlas is built the pixels stay on the CPU and go up in one go.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kPageSize, kPageSize, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 staging_ ? nullptr : px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); // pixel art
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    p.shelfX = 2; // the white texel plus a pixel of padding
    p.shelfH = 2;
    if (staging_) p.pixels = std::move(px);
    pages_.push_back(std::move(p));
    return static_cast<int>(pages_.size()) - 1;
}

bool GlRenderer::place(int w, int h, int& page, int& x, int& y)
{
    constexpr int kPad = 1; // keeps neighbours from bleeding in
    if (w <= 0 || h <= 0 || w + kPad > kPageSize || h + kPad > kPageSize) return false;
    page = static_cast<int>(pages_.size()) - 1;
    Page* p = &pages_[static_cast<size_t>(page)];
    if (p->shelfX + w + kPad > kPageSize) { // next shelf
        p->shelfY += p->shelfH;
        p->shelfX = 0;
        p->shelfH = 0;
    }
    if (p->shelfY + h + kPad > kPageSize) {
        page = newPage();
        p = &pages_[static_cast<size_t>(page)];
    }
    x = p->shelfX;
    y = p->shelfY;
    p->shelfX += w + kPad;
    p->shelfH = std::max(p->shelfH, h + kPad);
    return true;
}

namespace {

template <class R>
void setUV(R& r)
{
    constexpr float s = 1.0f / kPageSize;
    r.u0 = r.ax * s;
    r.v0 = r.ay * s;
    r.u1 = (r.ax + r.tw) * s;
    r.v1 = (r.ay + r.th) * s;
}

} // namespace

bool GlRenderer::upload(const Image& img, Region& out)
{
    int page = 0, x = 0, y = 0;
    if (!place(img.w, img.h, page, x, y)) return false;
    Page& p = pages_[static_cast<size_t>(page)];
    if (staging_) {
        for (int row = 0; row < img.h; ++row)
            std::ranges::copy_n(&img.rgba[static_cast<size_t>(row) * img.w * 4], static_cast<ptrdiff_t>(img.w) * 4,
                        &p.pixels[(static_cast<size_t>(y + row) * kPageSize + x) * 4]);
    } else {
        glBindTexture(GL_TEXTURE_2D, p.tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, img.w, img.h, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
    }
    out.page = page;
    out.ax = x;
    out.ay = y;
    setUV(out);
    return true;
}

const GlRenderer::Sprite* GlRenderer::sprite(std::string_view linkage)
{
    std::string key = lower(linkage);
    if (const auto it = sprites_.find(key); it != sprites_.end()) return it->second;
    const Sprite* s = nullptr;
    if (const SpriteInfo* info = assets_.find(key)) s = spriteById(info->id);
    sprites_.emplace(std::move(key), s);
    return s;
}

const GlRenderer::Sprite* GlRenderer::spriteById(int id)
{
    if (const auto it = spritesById_.find(id); it != spritesById_.end()) return it->second.get();
    std::unique_ptr<Sprite> s;
    if (const SpriteInfo* info = assets_.findById(id)) s = loadSprite(*info);
    const Sprite* result = s.get();
    spritesById_.emplace(id, std::move(s));
    return result;
}

GlRenderer::SpriteFiles GlRenderer::readSpriteFiles(const SpriteInfo& info) const
{
    SpriteFiles out;
    const int n = assets_.frameCount(info);
    if (n == 0) return out;
    out.frames = n;
    out.size.resize(static_cast<size_t>(n));
    out.visible.resize(static_cast<size_t>(n));
    out.offset.resize(static_cast<size_t>(n));
    if (info.named) out.images.resize(static_cast<size_t>(n));
    for (int f = 1; f <= n; ++f) {
        const auto i = static_cast<size_t>(f - 1);
        Image img;
        if (!assets_.loadFrame(info, f, img)) continue;
        out.size[i] = {img.w, img.h};
        out.visible[i] = cropToPixels(img, out.offset[i].x, out.offset[i].y);
        if (info.named) out.images[i] = std::move(img);
        else if (f == 1) out.first = std::move(img);
    }
    if (out.size[0].x > 0) out.origin = assets_.registration(info, out.size[0].x, out.size[0].y);
    out.actions = assets_.frameActions(info, n);
    // A blank frame 1 whose script jumps on at once (mswim: gotoAndPlay(2)) is
    // never seen; as a nesting candidate the frame it jumps to stands for it.
    const int jump = out.actions[0].gotoFrame;
    if (!info.named && out.visible[0].w == 0 && jump > 1 && jump <= n) assets_.loadFrame(info, jump, out.first);
    return out;
}

void GlRenderer::prefetchAll()
{
    // Reading is mostly waiting on file opens (thousands of small files), so
    // it is spread over more threads than cores.
    const std::span<const int> ids = assets_.ids();
    std::vector<SpriteFiles> files(ids.size());
    std::atomic<size_t> next{0};
    auto work = [&] {
        for (size_t i = next++; i < ids.size(); i = next++)
            if (const SpriteInfo* info = assets_.findById(ids[i])) files[i] = readSpriteFiles(*info);
    };
    {
        const unsigned count = std::clamp(2 * std::thread::hardware_concurrency(), 4u, 32u);
        std::vector<std::jthread> threads;
        std::ranges::generate_n(std::back_inserter(threads), count, [&] { return std::jthread{work}; });
    } // the jthreads join here
    for (size_t i = 0; i < ids.size(); ++i) prefetched_.emplace(ids[i], std::move(files[i]));
}

std::unique_ptr<GlRenderer::Sprite> GlRenderer::loadSprite(const SpriteInfo& info)
{
    SpriteFiles files;
    if (const auto it = prefetched_.find(info.id); it != prefetched_.end()) {
        files = std::move(it->second);
        prefetched_.erase(it);
    } else {
        files = readSpriteFiles(info);
    }
    const int n = files.frames;
    if (n == 0) return nullptr;
    auto s = std::make_unique<Sprite>();
    s->frames.resize(static_cast<size_t>(n)); // not resized again: pending_ points into it
    for (size_t i = 0; i < s->frames.size(); ++i) {
        Region& r = s->frames[i];
        r.w = files.size[i].x;
        r.h = files.size[i].y;
        r.tx = files.offset[i].x;
        r.ty = files.offset[i].y;
        Image& visible = files.visible[i];
        r.tw = visible.w;
        r.th = visible.h;
        if (visible.w == 0) continue; // missing or fully transparent: nothing to draw
        if (pending_) pending_->push_back({&r, std::move(visible)});
        else upload(visible, r);
    }
    if (files.origin) {
        s->origin = *files.origin;
        s->originKnown = true;
    }
    if (!s->originKnown) {
        // Only without the SWF (which has them all): clips whose frames
        // are built from placed images, so the shape bounds cannot recover
        // the registration point. Each is taken from
        // how the scripts place or collide with the clip:
        //   Chain_link: links at centre - 10, platforms at centre - 30,
        //               the ball at centre - 20 (top-left corners);
        //   tyle357 / Tyle358: col() is _X.._X+100, top edge _Y, 14 tall;
        //   tyle360: col() is _X.._X+60 with its top at _Y - 7;
        //   tyle324 / tyle325 (Piranha plants, 20x27): the head is the
        //            20x20 box at _X.._X+20, _Y.._Y+20 and the stem hangs
        //            below it, into the pipe (hidden at _Y = jump, a cell
        //            down, the whole plant is behind the pipe's tiles);
        //   tyle374 (the big switch-palace switch, 40x40): touch() is
        //            _X.._X+40 by _Y.._Y+40 (its shapes are only the pressed
        //            half, y 20..40, so they don't give the whole frame).
        static constexpr std::array<std::pair<std::string_view, Point>, 8> kKnownOrigins{{
            {"chain_link", {0, 0}},
            {"tyle357", {0, 0}},
            {"tyle358", {0, 0}},
            {"tyle360", {0, -7}},
            {"tyle324", {0, 0}},
            {"tyle325", {0, 0}},
            {"tyle374", {0, 0}},
            {"tyle338", {0, 0}}, // bullet in the left half, the torpedo across all 40 px
        }};
        const auto known = std::ranges::find(kKnownOrigins, std::string_view{info.linkage},
                                             &std::pair<std::string_view, Point>::first);
        if (known != kKnownOrigins.end()) {
            s->origin = known->second;
            s->originKnown = true;
        }
    }

    // The timeline when it plays by itself: frame scripts may stop the
    // playhead or send it back (stop(); gotoAndPlay(n); gotoAndStop(n)).
    const std::span<const FrameAction> actions = files.actions;
    auto act = [&](int f) -> const FrameAction& { return actions[static_cast<size_t>(f - 1)]; };
    // Entering frame f runs its script before anything is shown.
    auto enter = [&](int f, bool& stopped) {
        for (int hops = 0; hops < n && act(f).gotoFrame > 0; ++hops) {
            const FrameAction& a = act(f);
            stopped = stopped || a.stop;
            f = std::clamp(a.gotoFrame, 1, n);
        }
        stopped = stopped || act(f).stop;
        return f;
    };
    std::vector<int> firstSeen(static_cast<size_t>(n) + 1, -1);
    bool stopped = false;
    int f = enter(1, stopped);
    while (true) {
        if (stopped) { // held on this frame from here on
            s->loopStart = s->timeline.size();
            s->timeline.push_back(f);
            break;
        }
        if (firstSeen[static_cast<size_t>(f)] >= 0) {
            s->loopStart = static_cast<size_t>(firstSeen[static_cast<size_t>(f)]);
            break;
        }
        firstSeen[static_cast<size_t>(f)] = static_cast<int>(s->timeline.size());
        s->timeline.push_back(f);
        f = enter(f % n + 1, stopped);
    }

    if (info.named) {
        findNested(*s, info, files.images);
        findNestedOver(*s, info, files.images);
    }
    return s;
}

int GlRenderer::Sprite::frameAfter(long long ticks) const
{
    if (timeline.empty()) return 1;
    if (ticks < static_cast<long long>(timeline.size())) return timeline[static_cast<size_t>(std::max(ticks, 0LL))];
    const auto loop = static_cast<long long>(timeline.size() - loopStart);
    return timeline[loopStart + static_cast<size_t>((ticks - static_cast<long long>(loopStart)) % loop)];
}

void GlRenderer::buildCandidates()
{
    candidatesBuilt_ = true;
    Image img;
    for (const SpriteInfo* info : assets_.unnamed()) {
        if (const auto it = prefetched_.find(info->id); it != prefetched_.end()) {
            if (it->second.frames < 2 || it->second.first.w == 0) continue;
            img = it->second.first;
        } else {
            SpriteFiles files = readSpriteFiles(*info);
            if (files.frames < 2 || files.first.w == 0) continue;
            img = std::move(files.first);
        }
        Candidate c;
        c.info = info;
        c.canvasW = img.w;
        c.crop = cropToPixels(img, c.cropX, c.cropY);
        if (c.crop.w == 0) continue;
        c.mirrored = mirror(c.crop);
        const size_t i = candidates_.size();
        candidateIndex_.emplace(hashImage(c.crop), std::make_pair(i, false));
        candidateIndex_.emplace(hashImage(c.mirrored), std::make_pair(i, true));
        candidates_.push_back(std::move(c));
    }
}

void GlRenderer::findNested(Sprite& s, const SpriteInfo& info, std::span<const Image> images)
{
    if (!candidatesBuilt_) buildCandidates();
    for (size_t f = 0; f < images.size(); ++f) {
        if (images[f].w == 0) continue;
        int ox = 0, oy = 0;
        const Image crop = cropToPixels(images[f], ox, oy);
        if (crop.w == 0) continue;
        // A sprite's parts are defined before it: of the matches, the latest
        // one defined before this sprite.
        const Candidate* best = nullptr;
        bool bestFlip = false;
        const auto [lo, hi] = candidateIndex_.equal_range(hashImage(crop));
        for (auto it = lo; it != hi; ++it) {
            const Candidate& c = candidates_[it->second.first];
            const bool flip = it->second.second;
            if (c.info->id >= info.id || (best && c.info->id <= best->info->id)) continue;
            if (!sameImage(flip ? c.mirrored : c.crop, crop)) continue;
            best = &c;
            bestFlip = flip;
        }
        if (!best) continue;
        const Sprite* clip = spriteById(best->info->id);
        if (!clip) continue;
        Nested nest;
        nest.clip = clip;
        nest.clipId = best->info->id;
        nest.flip = bestFlip;
        nest.dx = bestFlip ? ox - (best->canvasW - best->cropX - crop.w) : ox - best->cropX;
        nest.dy = oy - best->cropY;
        if (s.nested.empty()) s.nested.resize(images.size());
        s.nested[f] = nest;
    }
    if (s.nested.empty()) return;

    // A blank frame (not frame 1) next to one that shows a nested clip: Flash
    // shows the same clip there, facing the other way, but JPEXS drew it at the
    // clip's blank frame 1. The swimming frames of Mario_26..29 are such a
    // pair: frame 7 is mswim mirrored, frame 6 (blank in the export) mswim.
    const std::vector<Nested> found = s.nested;
    for (size_t f = 1; f < images.size(); ++f) {
        if (images[f].w == 0 || found[f].clip) continue;
        int ox = 0, oy = 0;
        if (cropToPixels(images[f], ox, oy).w != 0) continue;
        for (const size_t nb : {f + 1, f - 1}) {
            if (nb == 0 || nb >= found.size() || !found[nb].clip) continue;
            const Nested& n = found[nb];
            // Only clips whose own frame 1 is blank: other blank frames are
            // meant to be (hidden or flashing objects).
            if (n.clip->frames.empty() || n.clip->frames[0].tw != 0) continue;
            Nested m = n;
            m.flip = !n.flip;
            m.dx = images[f].w - n.clip->frames[0].w - n.dx; // mirrored within the parent's canvas
            s.nested[f] = m;
            break;
        }
    }
}

void GlRenderer::findNestedOver(Sprite& s, const SpriteInfo& info, std::span<const Image> images)
{
    if (!candidatesBuilt_) buildCandidates();
    // A frame that is an earlier frame with an unnamed animation placed on
    // top (Tyle319's sand over the ground): the earlier frame is drawn under
    // the animation. The clip must cover every pixel that changed.
    for (size_t f = 1; f < images.size(); ++f) {
        if ((!s.nested.empty() && s.nested[f].clip) || images[f].w == 0) continue;
        for (size_t g = 0; g < f; ++g) {
            if (images[g].w != images[f].w || images[g].h != images[f].h) continue;
            if (!s.nested.empty() && s.nested[g].clip) continue;
            const auto box = diffBox(images[g], images[f]);
            if (!box) continue;
            const int bw = (*box)[2] - (*box)[0] + 1, bh = (*box)[3] - (*box)[1] + 1;
            const Candidate* best = nullptr;
            int bestX = 0, bestY = 0;
            for (const Candidate& c : candidates_) {
                if (c.info->id >= info.id || (best && c.info->id <= best->info->id)) continue;
                if (c.crop.w < bw || c.crop.h < bh || c.crop.w > images[f].w || c.crop.h > images[f].h) continue;
                for (int oy = std::max(0, (*box)[3] + 1 - c.crop.h); oy <= std::min((*box)[1], images[f].h - c.crop.h); ++oy)
                    for (int ox = std::max(0, (*box)[2] + 1 - c.crop.w); ox <= std::min((*box)[0], images[f].w - c.crop.w); ++ox)
                        if (!best || c.info->id > best->info->id)
                            if (composesTo(images[g], c.crop, ox, oy, images[f])) {
                                best = &c;
                                bestX = ox;
                                bestY = oy;
                            }
            }
            if (!best) continue;
            const Sprite* clip = spriteById(best->info->id);
            if (!clip) continue;
            Nested nest;
            nest.clip = clip;
            nest.clipId = best->info->id;
            nest.dx = bestX - best->cropX;
            nest.dy = bestY - best->cropY;
            nest.under = static_cast<int>(g) + 1;
            if (s.nested.empty()) s.nested.resize(images.size());
            s.nested[f] = nest;
            break;
        }
    }
}

const GlRenderer::Sprite* GlRenderer::tileSprite(int graph)
{
    if (graph <= 0) return nullptr;
    const auto g = static_cast<size_t>(graph);
    if (g >= tiles_.size()) {
        tiles_.resize(g + 1, nullptr);
        tileLooked_.resize(g + 1, false);
    }
    if (!tileLooked_[g]) {
        tiles_[g] = sprite(std::format("Tyle{}", graph));
        tileLooked_[g] = true;
    }
    return tiles_[g];
}

// ---------------------------------------------------------------------------
// Building the whole atlas at startup, and its cache file
// ---------------------------------------------------------------------------

namespace {

// Bump whenever what is cached changes meaning (the Region or Sprite fields,
// how frames are trimmed, timelines, nesting, the known origins in
// loadSprite()...): caches of other versions are rebuilt.
constexpr std::uint32_t kCacheVersion = 7; // bump whenever what loadSprite() works out changes (3: blank-frame-1 candidates, mirrored blank frames; 4: piranha plant origins; 5: bullet origin; 6: origins from the SWF; 7: animations placed over another frame)
constexpr std::string_view kCacheMagic = "SMF2ATLS";

struct Fnv {
    std::uint64_t h = 1469598103934665603ULL;
    void bytes(const void* p, size_t n)
    {
        const auto* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ULL;
    }
    template <class T>
    void value(const T& v)
    {
        bytes(&v, sizeof v);
    }
};

template <class T>
void put(std::ostream& out, const T& v)
{
    out.write(reinterpret_cast<const char*>(&v), sizeof v);
}

template <class T>
bool get(std::istream& in, T& v)
{
    return static_cast<bool>(in.read(reinterpret_cast<char*>(&v), sizeof v));
}

double secondsSince(std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

} // namespace

void GlRenderer::buildAtlas(const std::filesystem::path& cacheFile)
{
    const auto t0 = std::chrono::steady_clock::now();
    if (!assets_.valid()) {
        newPage(); // flat shapes still need the white texel
        return;
    }
    const std::uint64_t fingerprint = assetFingerprint();
    if (!cacheFile.empty() && readCache(cacheFile, fingerprint)) {
        atlasReport_ = std::format("atlas: {} sprites in {} pages, loaded from {} in {:.2f} s", spritesById_.size(),
                                   pages_.size(), cacheFile.string(), secondsSince(t0));
        return;
    }

    // Every sprite, parts before the clips made of them (ascending ids), with
    // their pixels set aside; then all of it packed and sent up at once.
    staging_ = true;
    std::vector<PendingFrame> pending;
    pending_ = &pending;
    newPage();
    prefetchAll();
    buildCandidates(); // from the prefetched first frames
    for (const int id : assets_.ids()) spriteById(id);
    pending_ = nullptr;
    prefetched_.clear();
    packPending(pending);
    pending.clear();
    pending.shrink_to_fit();
    for (Page& p : pages_) {
        glBindTexture(GL_TEXTURE_2D, p.tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kPageSize, kPageSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.pixels.data());
    }
    const double built = secondsSince(t0);
    std::string cached;
    if (!cacheFile.empty()) {
        writeCache(cacheFile, fingerprint);
        cached = std::format(", cached to {}", cacheFile.string());
    }
    for (Page& p : pages_) std::vector<unsigned char>{}.swap(p.pixels);
    staging_ = false;
    // Only needed to find nested animations while loading.
    candidates_.clear();
    candidateIndex_.clear();
    candidatesBuilt_ = false;
    atlasReport_ = std::format("atlas: {} sprites in {} pages, built from the PNGs in {:.2f} s{}", spritesById_.size(),
                               pages_.size(), built, cached);
}

void GlRenderer::packPending(std::vector<PendingFrame>& pending)
{
    // Identical frames (many sprites share pictures) get one spot.
    std::vector<size_t> uniques;                   // index into pending
    std::vector<std::vector<Region*>> users;       // per unique
    std::unordered_multimap<std::uint64_t, size_t> byHash; // -> index into uniques
    for (size_t i = 0; i < pending.size(); ++i) {
        const Image& img = pending[i].img;
        const std::uint64_t h = hashImage(img);
        const auto [lo, hi] = byHash.equal_range(h);
        const auto same = std::ranges::find_if(lo, hi, [&](const auto& entry) {
            return sameImage(pending[uniques[entry.second]].img, img);
        });
        if (same != hi) {
            users[same->second].push_back(pending[i].region);
            continue;
        }
        byHash.emplace(h, uniques.size());
        uniques.push_back(i);
        users.push_back({pending[i].region});
    }
    // Tallest first: shelves waste less.
    std::vector<size_t> order(uniques.size());
    std::ranges::copy(std::views::iota(size_t{0}, order.size()), order.begin());
    std::ranges::stable_sort(order, [&](size_t a, size_t b) {
        const Image& ia = pending[uniques[a]].img;
        const Image& ib = pending[uniques[b]].img;
        return ia.h != ib.h ? ia.h > ib.h : ia.w > ib.w;
    });
    for (const size_t u : order) {
        Region spot;
        const Image& img = pending[uniques[u]].img;
        spot.tw = img.w;
        spot.th = img.h;
        if (!upload(img, spot)) continue; // too big for a page: stays undrawn
        for (Region* r : users[u]) {
            r->page = spot.page;
            r->ax = spot.ax;
            r->ay = spot.ay;
            setUV(*r);
        }
    }
}

std::uint64_t GlRenderer::assetFingerprint() const
{
    // Names, sizes and modification times of everything the sprites are made
    // from: the PNGs, the shapes and the SWF (registration points) and the
    // scripts (frame actions). Cheap: the directory listing carries them.
    Fnv f;
    f.value(kCacheVersion);
    f.value(kPageSize);
    namespace fs = std::filesystem;
    for (const std::string_view sub : {"sprites", "shapes", "scripts"}) {
        const fs::path dir = assets_.root() / sub;
        const size_t skip = dir.native().size();
        std::vector<std::tuple<std::wstring, std::uintmax_t, long long>> files;
        std::error_code ec;
        for (fs::recursive_directory_iterator it{dir, ec}, end; !ec && it != end; it.increment(ec)) {
            std::error_code e2;
            if (!it->is_regular_file(e2)) continue;
            const std::uintmax_t size = it->file_size(e2);
            const long long time = static_cast<long long>(it->last_write_time(e2).time_since_epoch().count());
            files.emplace_back(it->path().native().substr(skip), size, time);
        }
        std::ranges::sort(files);
        f.value(files.size());
        for (const auto& [name, size, time] : files) {
            f.bytes(name.data(), name.size() * sizeof(wchar_t));
            f.value(size);
            f.value(time);
        }
    }
    // The SWF the registration points are read from (none: guessed).
    const fs::path& swf = assets_.swf();
    f.bytes(swf.native().data(), swf.native().size() * sizeof(wchar_t));
    std::error_code ec;
    if (!swf.empty()) {
        f.value(static_cast<std::uintmax_t>(fs::file_size(swf, ec)));
        f.value(static_cast<long long>(fs::last_write_time(swf, ec).time_since_epoch().count()));
    }
    return f.h;
}

void GlRenderer::writeCache(const std::filesystem::path& file, std::uint64_t fingerprint) const
{
    namespace fs = std::filesystem;
    fs::path tmp = file;
    tmp += ".tmp";
    {
        std::error_code ec;
        if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);
        std::ofstream out{tmp, std::ios::binary | std::ios::trunc};
        if (!out) return;
        out.write(kCacheMagic.data(), static_cast<std::streamsize>(kCacheMagic.size()));
        put(out, kCacheVersion);
        put(out, fingerprint);
        put(out, static_cast<std::int32_t>(kPageSize));
        put(out, static_cast<std::uint32_t>(pages_.size()));
        for (const Page& p : pages_) {
            const int used = std::min(kPageSize, p.shelfY + p.shelfH); // rows below are empty
            for (const int v : {p.shelfX, p.shelfY, p.shelfH, used}) put(out, static_cast<std::int32_t>(v));
            out.write(reinterpret_cast<const char*>(p.pixels.data()),
                      static_cast<std::streamsize>(static_cast<size_t>(kPageSize) * used * 4));
        }
        // Sorted by id so the file doesn't depend on hash map order.
        std::vector<int> ids;
        ids.reserve(spritesById_.size());
        std::ranges::copy(spritesById_ | std::views::keys, std::back_inserter(ids));
        std::ranges::sort(ids);
        put(out, static_cast<std::uint32_t>(ids.size()));
        for (const int id : ids) {
            const Sprite* s = spritesById_.at(id).get();
            put(out, static_cast<std::int32_t>(id));
            put(out, static_cast<std::uint8_t>(s ? 1 : 0));
            if (!s) continue;
            put(out, static_cast<std::uint32_t>(s->frames.size()));
            for (const Region& r : s->frames)
                for (const int v : {r.page, r.w, r.h, r.tx, r.ty, r.tw, r.th, r.ax, r.ay})
                    put(out, static_cast<std::int32_t>(v));
            put(out, static_cast<std::int32_t>(s->origin.x));
            put(out, static_cast<std::int32_t>(s->origin.y));
            put(out, static_cast<std::uint8_t>(s->originKnown));
            put(out, static_cast<std::uint32_t>(s->nested.size()));
            for (const Nested& n : s->nested) {
                put(out, static_cast<std::int32_t>(n.clip ? n.clipId : 0));
                put(out, static_cast<std::uint8_t>(n.flip));
                put(out, static_cast<std::int32_t>(n.dx));
                put(out, static_cast<std::int32_t>(n.dy));
                put(out, static_cast<std::int32_t>(n.under));
            }
            put(out, static_cast<std::uint32_t>(s->timeline.size()));
            for (const int v : s->timeline) put(out, static_cast<std::int32_t>(v));
            put(out, static_cast<std::uint32_t>(s->loopStart));
        }
        if (!out) {
            out.close();
            fs::remove(tmp, ec);
            return;
        }
    }
    std::error_code ec;
    fs::rename(tmp, file, ec); // replaces the old cache
    if (ec) fs::remove(tmp, ec);
}

bool GlRenderer::readCache(const std::filesystem::path& file, std::uint64_t fingerprint)
{
    std::ifstream in{file, std::ios::binary};
    if (!in) return false;
    std::array<char, kCacheMagic.size()> magic{};
    std::uint32_t version = 0;
    std::uint64_t fp = 0;
    std::int32_t pageSize = 0;
    std::uint32_t pageCount = 0;
    if (!in.read(magic.data(), static_cast<std::streamsize>(magic.size())) || !std::ranges::equal(magic, kCacheMagic))
        return false;
    if (!get(in, version) || version != kCacheVersion || !get(in, fp) || fp != fingerprint) return false;
    if (!get(in, pageSize) || pageSize != kPageSize || !get(in, pageCount) || pageCount == 0 || pageCount > 64)
        return false;

    // Read everything before touching OpenGL or the sprite maps, so a bad
    // file leaves nothing half-loaded.
    struct PageData {
        std::int32_t shelfX, shelfY, shelfH, used;
        std::vector<unsigned char> pixels;
    };
    std::vector<PageData> pages(pageCount);
    for (PageData& p : pages) {
        if (!get(in, p.shelfX) || !get(in, p.shelfY) || !get(in, p.shelfH) || !get(in, p.used)) return false;
        if (p.used < 0 || p.used > kPageSize) return false;
        p.pixels.assign(static_cast<size_t>(kPageSize) * kPageSize * 4, 0);
        if (!in.read(reinterpret_cast<char*>(p.pixels.data()),
                     static_cast<std::streamsize>(static_cast<size_t>(kPageSize) * p.used * 4)))
            return false;
    }
    std::uint32_t count = 0;
    if (!get(in, count) || count > 1000000) return false;
    std::unordered_map<int, std::unique_ptr<Sprite>> sprites;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::int32_t id = 0;
        std::uint8_t present = 0;
        if (!get(in, id) || !get(in, present)) return false;
        if (!present) {
            sprites.emplace(id, nullptr);
            continue;
        }
        auto s = std::make_unique<Sprite>();
        std::uint32_t frames = 0;
        if (!get(in, frames) || frames == 0 || frames > 100000) return false;
        s->frames.resize(frames);
        for (Region& r : s->frames) {
            std::array<std::int32_t, 9> v{};
            for (std::int32_t& x : v)
                if (!get(in, x)) return false;
            r.page = v[0];
            r.w = v[1];
            r.h = v[2];
            r.tx = v[3];
            r.ty = v[4];
            r.tw = v[5];
            r.th = v[6];
            r.ax = v[7];
            r.ay = v[8];
            if (r.tw > 0 && (r.page < 0 || r.page >= static_cast<int>(pageCount))) return false;
            setUV(r);
        }
        std::int32_t ox = 0, oy = 0;
        std::uint8_t known = 0;
        std::uint32_t nested = 0;
        if (!get(in, ox) || !get(in, oy) || !get(in, known) || !get(in, nested)) return false;
        s->origin = {ox, oy};
        s->originKnown = known != 0;
        if (nested != 0 && nested != frames) return false;
        s->nested.resize(nested);
        for (Nested& n : s->nested) {
            std::int32_t clipId = 0, dx = 0, dy = 0, under = 0;
            std::uint8_t flip = 0;
            if (!get(in, clipId) || !get(in, flip) || !get(in, dx) || !get(in, dy) || !get(in, under)) return false;
            if (under < 0 || under > static_cast<std::int32_t>(frames)) return false;
            n.under = under;
            n.clipId = clipId;
            n.flip = flip != 0;
            n.dx = dx;
            n.dy = dy;
        }
        std::uint32_t steps = 0;
        if (!get(in, steps) || steps > 100000) return false;
        s->timeline.resize(steps);
        for (int& v : s->timeline) {
            std::int32_t x = 0;
            if (!get(in, x)) return false;
            v = x;
        }
        std::uint32_t loopStart = 0;
        if (!get(in, loopStart) || (steps > 0 && loopStart >= steps)) return false;
        s->loopStart = loopStart;
        sprites.emplace(id, std::move(s));
    }
    // Nested animations point at other sprites.
    for (auto& [id, s] : sprites) {
        if (!s) continue;
        for (Nested& n : s->nested) {
            if (n.clipId == 0) continue;
            const auto it = sprites.find(n.clipId);
            if (it == sprites.end() || !it->second) return false;
            n.clip = it->second.get();
        }
    }

    for (PageData& d : pages) {
        newPage();
        Page& p = pages_.back();
        glBindTexture(GL_TEXTURE_2D, p.tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kPageSize, kPageSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, d.pixels.data());
        p.shelfX = d.shelfX;
        p.shelfY = d.shelfY;
        p.shelfH = d.shelfH;
    }
    spritesById_ = std::move(sprites);
    return true;
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void GlRenderer::draw(const Game& game, int fbWidth, int fbHeight)
{
    verts_.clear();
    batches_.clear();
    clip_ = {};

    rect(0, 0, kScreenWidth, kScreenHeight, {0.42f, 0.66f, 0.95f, 1}); // stage colour
    if (const Layer* level = game.level()) {
        const bool sprites = assets_.valid();
        if (sprites) {
            drawBackground(game);
            // The layers are clips on _root, stacked by Layer_n_Param[8].
            std::array<const Layer*, 2> layers{level, game.level2()};
            if (layers[1] && layers[1]->depth < level->depth) std::swap(layers[0], layers[1]);
            for (const Layer* l : layers) {
                if (l) drawLayerAndClips(game, *l);
            }
        }
        if (!sprites || showCollision_) {
            const float a = sprites ? 0.5f : 1.0f;
            if (game.level2()) drawCollisionLayer(*game.level2(), 0.55f * a);
            drawCollisionLayer(*level, a);
            drawCollisionEntities(game, a);
        }
    }

    // Letterbox the 4:3 stage into the window.
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, fbWidth, fbHeight);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    const float scale = std::min(static_cast<float>(fbWidth) / kScreenWidth, static_cast<float>(fbHeight) / kScreenHeight);
    const int vw = static_cast<int>(kScreenWidth * scale);
    const int vh = static_cast<int>(kScreenHeight * scale);
    glViewport((fbWidth - vw) / 2, (fbHeight - vh) / 2, vw, vh);

    glUseProgram(program_);
    glUniform4f(projUniform_, 1.0f / (kScreenWidth / 2), -1.0f / (kScreenHeight / 2), -1, 1);
    flush();
}

namespace {
constexpr int kExtPage = 1 << 20; // batch pages from here on are addTexture() textures
} // namespace

void GlRenderer::flush()
{
    if (!verts_.empty()) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(program_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        // One upload per frame into a buffer of a steady size: the buffer is
        // orphaned at the same size each time and only grows (doubling). Some
        // drivers (Intel's GL driver from 2022) flicker and crash when buffers
        // are reallocated at varying sizes several times a frame.
        const size_t bytes = verts_.size() * sizeof(Vertex);
        if (bytes > vboBytes_) vboBytes_ = std::max<size_t>(bytes, vboBytes_ * 2);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vboBytes_), nullptr, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes), verts_.data());
        glActiveTexture(GL_TEXTURE0);
        Clip clip{-1, -1, -1, -1}; // forces the first batch to set the scissor state
        int filter = -2;           // and the colour matrix
        for (const Batch& b : batches_) { // one per texture, clip or filter change
            if (b.filter != filter) {
                filter = b.filter;
                setColorFilter(colorMatrixUniform_, colorOffsetUniform_, filter);
            }
            if (!(b.clip == clip)) {
                clip = b.clip;
                if (clip.w > 0 && clip.h > 0) {
                    glEnable(GL_SCISSOR_TEST);
                    glScissor(clip.x, clip.y, clip.w, clip.h);
                } else {
                    glDisable(GL_SCISSOR_TEST);
                }
            }
            const unsigned tex = b.page >= kExtPage ? extTextures_[static_cast<size_t>(b.page - kExtPage)]
                                                    : pages_[static_cast<size_t>(b.page)].tex;
            glBindTexture(GL_TEXTURE_2D, tex);
            glDrawArrays(GL_TRIANGLES, b.first, b.count);
        }
        glDisable(GL_SCISSOR_TEST);
        glBindVertexArray(0);
    }
    verts_.clear();
    batches_.clear();
}

// ---------------------------------------------------------------------------
// Canvas
// ---------------------------------------------------------------------------

void GlRenderer::beginCanvas(int fbWidth, int fbHeight, Rgba clear)
{
    verts_.clear();
    batches_.clear();
    xfX_ = xfY_ = 0;
    xfS_ = 1;
    clip_ = {};
    canvasH_ = fbHeight;
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, fbWidth, fbHeight);
    glClearColor(clear.r, clear.g, clear.b, clear.a);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(program_);
    glUniform4f(projUniform_, 2.0f / std::max(fbWidth, 1), -2.0f / std::max(fbHeight, 1), -1, 1);
}

void GlRenderer::setClip(int x, int y, int w, int h)
{
    // Recorded with the batches; the whole canvas is drawn once in endCanvas().
    clip_ = w > 0 && h > 0 ? Clip{x, canvasH_ - y - h, w, h} : Clip{};
}

void GlRenderer::fillRect(float x, float y, float w, float h, Rgba c)
{
    rect(x, y, w, h, {c.r, c.g, c.b, c.a});
}

void GlRenderer::line(float x0, float y0, float x1, float y1, float width, Rgba c)
{
    if (c.a <= 0) return;
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len <= 0) return fillRect(x0 - width / 2, y0 - width / 2, width, width, c);
    // Half the width across the segment, and as much past each end.
    const float nx = -dy / len * width / 2, ny = dx / len * width / 2;
    const float ex = dx / len * width / 2, ey = dy / len * width / 2;
    quad(x0 - ex + nx, y0 - ey + ny, x1 + ex + nx, y1 + ey + ny, x1 + ex - nx, y1 + ey - ny, x0 - ex - nx, y0 - ey - ny,
         {c.r, c.g, c.b, c.a});
}

namespace {

// The frame a level editor shows for graphic `graph` of n frames: animated
// tiles loop frames 2..n-1 (as in drawLayerAndClips()); objects (Tyle300+)
// keep frame 1 empty for their frame-1 script, so theirs is the first frame
// with pixels.
template <class SpriteT>
int editorFrame(const SpriteT& s, int graph, long long tick, int firstObject)
{
    const auto n = static_cast<long long>(s.frames.size());
    const bool animated = graph < firstObject || (graph >= 385 && graph <= 393);
    if (animated) return n >= 3 ? static_cast<int>(2 + tick % (n - 2)) : 1;
    const auto shown = std::ranges::find_if(s.frames, [](const auto& r) { return r.tw > 0; });
    return shown == s.frames.end() ? 1 : static_cast<int>(shown - s.frames.begin()) + 1;
}

// Objects shown with the original editor's picture, frame Srites_ID + column %
// Srites_Mode of Editor_sprites (Editor's frame-1 script), instead of their
// own clip: clips that show nothing, or only a piece, until their script runs,
// and objects whose variant (they act by column) looks different.
struct EditorPicture {
    int graph;
    int frame;     // Srites_ID[graph - 300]
    int perColumn; // Srites_Mode[graph - 300]
};
constexpr std::array kEditorPictures{std::to_array<EditorPicture>({
    {340, 36, 2},  // ring of Boo buddies (its frames build the ring, see builtPictures)
    {364, 14, 1},  // Lakitu's cloud, with its Lakitu
    {371, 93, 1},  // slope filler ("S")
    {378, 62, 3},  // generator, G1-G3
    {380, 98, 3},  // auto-scroll, A1-A3
    {384, 113, 3}, // auto-scroll, A4-A6
    // Objects whose variant (by column) looks different: the original
    // editor's picture of each.
    {322, 19, 2},  // Chuck: clapping / hopping
    {323, 21, 2},  // Chuck: baseballs / footballs
    {327, 116, 2}, // blue Koopa: walking / sliding
    {348, 42, 2},  // spark / fuzzy
    {360, 79, 2},  // stone log / grass island
    {362, 81, 2},  // winged platform with a Hammer Bro / empty
    {365, 32, 2},  // Big Boo / Banzai Bill
    {366, 71, 2},  // spiked ball / Porcupuffer
    {374, 94, 4},  // switch-palace block: green, yellow, red, blue
})};

// Pictures the game builds when an object starts, drawn by the editor as they
// are then: each part is a clip frame with its box's top-left at (dx, dy) from
// the cell's top-left. pathRadius (> 0): the circle the parts turn along,
// around the cell's centre, drawn faintly.
struct Part {
    std::string_view clip;
    int frame;
    float dx, dy;
};
struct BuiltPicture {
    int graph;
    std::vector<Part> parts;
    float pathRadius;
    bool ownFrame; // the object's own picture is drawn too (the pivot block)
};

// orbit(angle, radius) of the game's scripts: int(radius * cos), int(radius * sin).
std::pair<float, float> orbitAt(double angleDeg, double radius)
{
    const double a = angleDeg * 3.141592653589793 / 180;
    return {static_cast<float>(static_cast<int>(radius * std::cos(a))), static_cast<float>(static_cast<int>(radius * std::sin(a)))};
}

// The chained objects: Chain_link frame 2 links 20 px apart, frame 3 a 60 x 20
// platform centred on the arm's end, frame 1 the ball and chain's links and
// frame 9 its 40 x 40 ball (Platforms.cpp). Links sit at centre + orbit - 10.
std::vector<Part> chainArms(int arms, double startAngle, int links, double platformRadius)
{
    std::vector<Part> parts;
    for (int k = 0; k < arms; ++k)
        for (int i = 0; i < links; ++i) {
            const auto [px, py] = orbitAt(startAngle + k * 120, 20.0 * (i + 1));
            parts.push_back({"Chain_link", 2, px, py});
        }
    for (int k = 0; k < arms; ++k) {
        const auto [px, py] = orbitAt(startAngle + k * 120, platformRadius);
        parts.push_back({"Chain_link", 3, px - 20, py});
    }
    return parts;
}

std::span<const BuiltPicture> builtPictures()
{
    static const std::vector<BuiltPicture> pictures = [] {
        std::vector<BuiltPicture> v;
        // Editor_sprites frames 36 and 37 (the ring of Boo buddies) are empty:
        // their script attaches ten "Boo budies" around the cell, every 30
        // degrees from 30, 100 px out, at frames 1, 3, 5, 1, ...
        BuiltPicture ring{340, {}, 0, false};
        for (int i = 0; i < 10; ++i) {
            const auto [px, py] = orbitAt(30.0 * (i + 1), 100);
            ring.parts.push_back({"Boo budies", i * 2 % 6 + 1, 10 + px, 10 + py});
        }
        v.push_back(std::move(ring));
        v.push_back({302, chainArms(3, 0, 3, 60), 60, true});    // three arms from 0 degrees
        v.push_back({356, chainArms(1, 270, 3, 60), 60, true});  // one arm, pointing up
        v.push_back({359, chainArms(1, -90, 5, 100), 0, true});  // swings, it does not turn
        BuiltPicture ball{345, {}, 70, true};                     // two links and the ball, up
        for (int i = 0; i < 2; ++i) {
            const auto [px, py] = orbitAt(270, 20.0 * (i + 1));
            ball.parts.push_back({"Chain_link", 1, px, py});
        }
        const auto [bx, by] = orbitAt(270, 70);
        ball.parts.push_back({"Chain_link", 9, bx - 10, by - 10});
        v.push_back(std::move(ball));
        // Gates (Goals.cpp): the clip is the back post; the tape (behind) and
        // the front post are Chain_link frames added when they start. The
        // goal's tape starts 130 px down and moves up and down.
        v.push_back({370, {{"Chain_link", 5, 10, 130}, {"Chain_link", 6, 40, 0}}, 0, true});
        v.push_back({375, {{"Chain_link", 7, 6, 30}, {"Chain_link", 8, 30, 0}}, 0, true});
        return v;
    }();
    return pictures;
}

const BuiltPicture* builtPicture(int graph)
{
    const std::span<const BuiltPicture> pictures = builtPictures();
    const auto it = std::ranges::find(pictures, graph, &BuiltPicture::graph);
    return it == pictures.end() ? nullptr : &*it;
}

} // namespace

bool GlRenderer::editorPicture(int graph, int column, long long tick, const Sprite*& s, int& frame)
{
    if (const auto p = std::ranges::find(kEditorPictures, graph, &EditorPicture::graph); p != kEditorPictures.end()) {
        if (const Sprite* e = sprite("Editor_sprites")) {
            s = e;
            frame = p->frame + (column % p->perColumn + p->perColumn) % p->perColumn;
            return true;
        }
    }
    s = tileSprite(graph);
    if (!s) return false;
    frame = editorFrame(*s, graph, tick, kFirstObjectGraphic);
    return true;
}

bool GlRenderer::drawGraphic(int graph, float x, float y, float scale, long long tick, float alpha, int column,
                             bool withPath)
{
    const Sprite* s = nullptr;
    int f = 1;
    if (!editorPicture(graph, column, tick, s, f)) return false;
    const BuiltPicture* built = builtPicture(graph);
    if (withPath && built && built->pathRadius > 0) {
        // The path, under everything: a faint circle around the cell's centre.
        constexpr int kSegments = 48;
        const float cx = x + 10 * scale, cy = y + 10 * scale, r = built->pathRadius * scale;
        for (int i = 0; i < kSegments; i += 2) { // dashed
            const float a0 = 6.2831853f * i / kSegments, a1 = 6.2831853f * (i + 1) / kSegments;
            line(cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1), cy + r * std::sin(a1), 1,
                 {1, 1, 1, 0.35f * alpha});
        }
    }
    xfX_ = x;
    xfY_ = y;
    xfS_ = scale;
    if (!built || built->ownFrame) blit(*s, f, 0, 0, T, T, alpha, tick);
    if (built)
        for (const Part& p : built->parts)
            if (const Sprite* ps = sprite(p.clip)) blit(*ps, p.frame, p.dx, p.dy, T, T, alpha, tick);
    xfX_ = xfY_ = 0;
    xfS_ = 1;
    return true;
}

bool GlRenderer::graphicBounds(int graph, float& x0, float& y0, float& x1, float& y1, int column, bool withPath)
{
    bool found = false;
    auto grow = [&](float a0, float b0, float a1, float b1) {
        if (!found) {
            x0 = a0, y0 = b0, x1 = a1, y1 = b1;
            found = true;
            return;
        }
        x0 = std::min(x0, a0);
        y0 = std::min(y0, b0);
        x1 = std::max(x1, a1);
        y1 = std::max(y1, b1);
    };
    // A frame's visible pixels (or its whole box, if the atlas has no trim
    // for it) placed with its top-left box corner at (dx, dy).
    auto add = [&](const Sprite& s, int frame, float dx, float dy) {
        if (s.frames.empty()) return;
        const Region& r = s.frames[static_cast<size_t>(std::clamp(frame, 1, static_cast<int>(s.frames.size())) - 1)];
        if (r.w <= 0) return;
        const float px = dx + (s.originKnown ? static_cast<float>(s.origin.x) : (T - r.w) / 2);
        const float py = dy + (s.originKnown ? static_cast<float>(s.origin.y) : T - r.h);
        const bool any = r.tw > 0;
        const float a0 = px + (any ? r.tx : 0), b0 = py + (any ? r.ty : 0);
        grow(a0, b0, a0 + (any ? r.tw : r.w), b0 + (any ? r.th : r.h));
    };
    const Sprite* s = nullptr;
    int f = 1;
    if (!editorPicture(graph, column, 0, s, f)) return false;
    const BuiltPicture* built = builtPicture(graph);
    if (!built || built->ownFrame) add(*s, f, 0, 0);
    if (built) {
        for (const Part& p : built->parts)
            if (const Sprite* ps = sprite(p.clip)) add(*ps, p.frame, p.dx, p.dy);
        if (withPath && built->pathRadius > 0) grow(10 - built->pathRadius, 10 - built->pathRadius, 10 + built->pathRadius, 10 + built->pathRadius);
    }
    return found;
}

bool GlRenderer::drawSprite(std::string_view linkage, int frame, float x, float y, float boxW, float boxH,
                            float scale, float alpha)
{
    const Sprite* s = sprite(linkage);
    if (!s) return false;
    xfX_ = x;
    xfY_ = y;
    xfS_ = scale;
    blit(*s, frame, 0, 0, boxW, boxH, alpha);
    xfX_ = xfY_ = 0;
    xfS_ = 1;
    return true;
}

bool GlRenderer::drawBackdrop(int id, float x, float y, float scroll, float scale, float width)
{
    const Sprite* s = sprite(std::format("BG{}", id));
    if (!s || s->frames[0].w <= 0 || scale <= 0) return false;
    const Region& r = s->frames[0];
    const auto w = static_cast<float>(r.w);
    xfX_ = x;
    xfY_ = y;
    xfS_ = scale;
    float at = -std::fmod(scroll, w);
    if (at > 0) at -= w;
    for (; at < width / scale; at += w) image(r, at, 0, 1);
    xfX_ = xfY_ = 0;
    xfS_ = 1;
    return true;
}

int GlRenderer::addTexture(unsigned glTexture)
{
    extTextures_.push_back(glTexture);
    return static_cast<int>(extTextures_.size()) - 1;
}

void GlRenderer::textured(int texture, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                          Rgba c)
{
    const int page = kExtPage + texture;
    const Color k{c.r, c.g, c.b, c.a};
    vertex(x, y, u0, v0, k, page);
    vertex(x + w, y, u1, v0, k, page);
    vertex(x + w, y + h, u1, v1, k, page);
    vertex(x, y, u0, v0, k, page);
    vertex(x + w, y + h, u1, v1, k, page);
    vertex(x, y + h, u0, v1, k, page);
}

void GlRenderer::endCanvas()
{
    flush();
    glDisable(GL_SCISSOR_TEST);
}

void GlRenderer::drawBackground(const Game& game)
{
    const int id = game.background();
    if (id == 11) return; // no BG clip
    const Sprite* s = sprite(std::format("BG{}", id));
    if (!s || s->frames[0].w <= 0) return;

    // BG.BGX(): the background moves a third of the camera's horizontal
    // motion and repeats (two copies swapped around as it scrolls).
    const Region& r = s->frames[0];
    float x = std::fmod(static_cast<float>(game.cam.camX) / 3.0f, static_cast<float>(r.w));
    if (x > 0) x -= static_cast<float>(r.w);
    for (; x < kScreenWidth; x += static_cast<float>(r.w)) image(r, x, 0, 1);
}

void GlRenderer::drawLayerAndClips(const Game& game, const Layer& layer)
{
    // Clips whose parent is this layer (null parent = _root.level), back to front.
    const Layer* level = game.level();
    order_.clear();
    for (const auto& up : game.clips()) {
        const Entity& e = *up;
        if (!e.alive() || !e.visible || e.clipName().empty()) continue;
        if ((e.parent ? e.parent : level) == &layer) order_.push_back(&e);
    }
    std::ranges::stable_sort(order_, {}, &Entity::depth);

    // The cells on screen, plus a margin for clips bigger than a tile. Row-major
    // order is ascending tile depth, so the sorted clips merge in as we go.
    constexpr long long kTileDepthBase = 1 - (1LL << 24); // Game::onTileAttached
    const long long frame = game.frameCount();
    const int c0 = asInt(-layer.clipX / kTileSize) - 3;
    const int r0 = asInt(-layer.clipY / kTileSize) - 2;
    size_t next = 0;
    for (int r = r0; r < r0 + 20; ++r) {
        for (int c = c0; c < c0 + 24; ++c) {
            const int graph = layer.graphAt(r, c);
            const Sprite* s = tileSprite(graph);
            if (!s) continue;
            const long long tileDepth = static_cast<long long>(r) * layer.tileW + c + kTileDepthBase;
            while (next < order_.size() && order_[next]->depth < tileDepth) drawClip(layer, *order_[next++], frame);
            // A clip attached at this tile's depth (a bumped block's Hit_box,
            // a tile with a script) replaced the tile's clip: only it shows.
            if (const Entity* held = game.tileClip(layer, r, c); held && held->visible) continue;
            // Animated tiles follow Anim_sync: they loop frames 2..n-1 (the last
            // frame jumps back to 2; frame 1 is often blank). Object clips are
            // shown at their first frame, except Tyle385-393 (munchers and other
            // animated hazards), which are Anim_sync tiles despite their ids.
            const auto n = static_cast<long long>(s->frames.size());
            const bool animated = graph < kFirstObjectGraphic || (graph >= 385 && graph <= 393);
            const int f = (animated && n >= 3) ? static_cast<int>(2 + frame % (n - 2)) : 1;
            blit(*s, f, static_cast<float>(layer.clipX + c * T), static_cast<float>(layer.clipY + r * T), T, T);
        }
    }
    while (next < order_.size()) drawClip(layer, *order_[next++], frame);
}

void GlRenderer::drawClip(const Layer& layer, const Entity& e, long long tick)
{
    // Hit_box frames 11 and 13 (a bumped brick, Type 9 / 11) hold the brick
    // tile (tyle385), which syncs itself to Anim_sync on its first frame, so
    // the export has them blank. Drawn here as the tile is (frame 12, a
    // shattered brick, is blank on purpose).
    if ((e.frame == 11 || e.frame == 13) && e.clipName() == "Hit_box") {
        if (const Sprite* brick = tileSprite(385); brick && brick->frames.size() >= 3) {
            const auto n = static_cast<long long>(brick->frames.size());
            blit(*brick, static_cast<int>(2 + tick % (n - 2)), static_cast<float>(layer.clipX + e.x),
                 static_cast<float>(layer.clipY + e.y), T, T);
        }
        return;
    }
    const Sprite* s = sprite(e.clipName());
    if (!s) return;
    // How long it has shown this frame (the simulation keeps count, on screen
    // or not): a new frame or clip restarts the nested animation, like Flash
    // creating the placed sprite afresh.
    long long age = 0;
    if (!s->nested.empty() && e.shownFrame == e.frame && e.shownClip == e.clipName())
        age = std::max(0LL, tick - e.frameSince);
    const float bw = e.w > 0 ? static_cast<float>(e.w) : T;
    const double artH = e.artH(); // the box the pictures are laid out for (see Entity::artH)
    const float bh = artH > 0 ? static_cast<float>(artH) : T;
    // _alpha (Mario blinking after a hit, fading ghosts and platforms) and
    // filters (a star Mario's palette).
    const float alpha = static_cast<float>(std::clamp(e.alpha, 0, 100)) / 100.0f;
    if (alpha <= 0) return;
    filter_ = e.colorFilter;
    blit(*s, e.frame, static_cast<float>(layer.clipX + e.x), static_cast<float>(layer.clipY + e.y), bw, bh, alpha,
         age);
    filter_ = -1;
}

void GlRenderer::blit(const Sprite& s, int frame, float x, float y, float boxW, float boxH, float alpha,
                      long long age)
{
    if (s.frames.empty()) return;
    const int f = std::clamp(frame, 1, static_cast<int>(s.frames.size()));
    const Region& r = s.frames[static_cast<size_t>(f - 1)];
    if (r.w <= 0) return;
    // Top-left of this frame's PNG. Without a known registration point: for a
    // 20x20 tile this is simply the cell.
    const float px = s.originKnown ? x + s.origin.x : x + (boxW - r.w) / 2;
    const float py = s.originKnown ? y + s.origin.y : y + boxH - r.h;
    if (!s.nested.empty()) {
        const Nested& n = s.nested[static_cast<size_t>(f - 1)];
        if (n.clip) {
            if (n.under > 0) {
                const Region& u = s.frames[static_cast<size_t>(n.under - 1)];
                if (u.w > 0) image(u, px, py, alpha);
            }
            const int nf = n.clip->frameAfter(age);
            const Region& nr = n.clip->frames[static_cast<size_t>(std::clamp(nf, 1, static_cast<int>(n.clip->frames.size())) - 1)];
            if (nr.w > 0) image(nr, px + n.dx, py + n.dy, alpha, n.flip);
            return;
        }
    }
    image(r, px, py, alpha);
}

// ---------------------------------------------------------------------------
// Collision view (flat shapes from the collision map)
// ---------------------------------------------------------------------------

void GlRenderer::drawCollisionLayer(const Layer& layer, float alpha)
{
    // Only the cells on screen. clipX/clipY are the layer's on-screen offset.
    const int c0 = asInt(-layer.clipX / kTileSize) - 1;
    const int r0 = asInt(-layer.clipY / kTileSize) - 1;
    for (int r = r0; r < r0 + 14; ++r) {
        for (int c = c0; c < c0 + 18; ++c) {
            const int map = layer.mapAt(r, c);
            const int graph = layer.graphAt(r, c);
            if (map <= 0 && graph <= 0) continue;
            drawCollisionTile(map, graph, static_cast<float>(layer.clipX + c * T),
                              static_cast<float>(layer.clipY + r * T), alpha);
        }
    }
}

void GlRenderer::drawCollisionTile(int map, int graph, float x, float y, float alpha)
{
    const Color ground{kGround[0], kGround[1], kGround[2], alpha};

    Slope s;
    if (slopeFor(map, s)) {
        // Fill between the surface line and the tile edge, sampled so a line
        // leaving the tile is clamped correctly.
        constexpr int kSteps = 4;
        for (int i = 0; i < kSteps; ++i) {
            const float xa = T * i / kSteps;
            const float xb = T * (i + 1) / kSteps;
            const float ya = std::clamp(s.a + s.b * xa, 0.0f, T);
            const float yb = std::clamp(s.a + s.b * xb, 0.0f, T);
            if (s.ceiling) {
                quad(x + xa, y, x + xb, y, x + xb, y + yb, x + xa, y + ya, ground);
            } else {
                quad(x + xa, y + ya, x + xb, y + yb, x + xb, y + T, x + xa, y + T, ground);
            }
        }
        return;
    }

    switch (map) {
    case 1: // solid; graph 211 is a used block
        rect(x, y, T, T, graph == 211 ? Color{0.45f, 0.30f, 0.15f, alpha} : ground);
        rect(x, y, T, 2, {0.35f, 0.75f, 0.25f, alpha * (graph == 211 ? 0.0f : 1.0f)});
        return;
    case 2: // one-way platform
        rect(x, y, T, 5, {0.85f, 0.70f, 0.45f, alpha});
        return;
    case 3: // coin
        quad(x + 10, y + 3, x + 16, y + 10, x + 10, y + 17, x + 4, y + 10, {1.0f, 0.85f, 0.1f, alpha});
        return;
    case 12: // hurts on contact
        rect(x, y + 8, T, 12, {0.35f, 0.35f, 0.4f, alpha});
        for (int i = 0; i < 4; ++i) tri(x + i * 5.f, y + 8, x + i * 5.f + 2.5f, y, x + i * 5.f + 5, y + 8, {0.85f, 0.2f, 0.2f, alpha});
        return;
    case 35: // water
        rect(x, y, T, T, {0.15f, 0.35f, 0.85f, 0.45f * alpha});
        return;
    case 36: // vine
        rect(x + 8, y, 4, T, {0.15f, 0.6f, 0.2f, alpha});
        return;
    case 53:
    case 54: // pipe exit marker
        rect(x + 2, y + 2, T - 4, T - 4, {0.1f, 0.8f, 0.3f, 0.35f * alpha});
        return;
    case 55: // ? block family
        rect(x, y, T, T, {0.95f, 0.72f, 0.1f, alpha});
        rect(x + 7, y + 5, 6, 8, {0.6f, 0.35f, 0.05f, alpha});
        return;
    case 56: // lava / instant death
        rect(x, y, T, T, {0.95f, 0.3f, 0.05f, alpha});
        return;
    case 57: // door
        rect(x + 3, y, T - 6, T, {0.35f, 0.2f, 0.1f, alpha});
        return;
    case 58: // solid from below, crushes from inside
        rect(x, y, T, T, {0.5f, 0.5f, 0.55f, alpha});
        return;
    case 59: // brick
        rect(x, y, T, T, {0.75f, 0.4f, 0.15f, alpha});
        rect(x, y + 9, T, 2, {0.4f, 0.2f, 0.05f, alpha});
        return;
    default:
        break;
    }

    // Objects with their own script (enemies, items) are not simulated yet:
    // mark where they would appear.
    if (graph >= kFirstObjectGraphic && graph <= 393) {
        rect(x + 4, y + 4, T - 8, T - 8, {0.9f, 0.2f, 0.9f, 0.6f * alpha});
    } else if (map <= 0 && graph > 0) {
        // Purely decorative tile (scenery, fills): faint, so it cannot be
        // mistaken for something Mario collides with.
        rect(x, y, T, T, {1.0f, 1.0f, 1.0f, 0.12f * alpha});
    }
}

void GlRenderer::drawCollisionEntities(const Game& game, float alpha)
{
    for (const auto& up : game.clips()) {
        const Entity& e = *up;
        if (!e.alive() || !e.visible) continue;

        if (const auto* hb = dynamic_cast<const HitBox*>(&e)) {
            const float x = static_cast<float>(hb->parent().clipX + e.x);
            const float y = static_cast<float>(hb->parent().clipY + e.y);
            rect(x, y, T, T, {0.95f, 0.72f, 0.1f, alpha});
        } else if (const auto* box = dynamic_cast<const BoxObject*>(&e)) {
            const float x = static_cast<float>(box->parent().clipX + e.x);
            const float y = static_cast<float>(box->parent().clipY + e.y);
            switch (box->boxType()) {
            case 1: quad(x + 10, y + 3, x + 16, y + 10, x + 10, y + 17, x + 4, y + 10, {1, 0.85f, 0.1f, alpha}); break;
            case 8: rect(x + 8, y, 4, T, {0.15f, 0.6f, 0.2f, alpha}); break;
            case 7: break; // message box: nothing visible on the map
            default: rect(x + 2, y + 2, T - 4, T - 4, {0.9f, 0.2f, 0.9f, alpha}); break; // item placeholder
            }
        }
    }

    // The player's hitbox, on top.
    if (const Entity* p = game.player(); p && p->visible) {
        const Layer& level = *game.level();
        const float x = static_cast<float>(level.clipX + p->x);
        const float y = static_cast<float>(level.clipY + p->y);
        const float w = static_cast<float>(p->w);
        const float h = static_cast<float>(p->h);
        const bool dead = dynamic_cast<const MarioDead*>(p) != nullptr;
        rect(x, y, w, h, dead ? Color{0.5f, 0.1f, 0.1f, alpha} : Color{0.9f, 0.15f, 0.1f, alpha});
        rect(x, y, w, std::min(h, 5.0f), {0.95f, 0.85f, 0.7f, alpha}); // face
        const float eyeX = p->lr == 2 ? x + 2 : x + w - 5;              // lr: 1 right, 2 left
        rect(eyeX, y + 1, 3, 3, {0.1f, 0.1f, 0.1f, alpha});
    }
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

void GlRenderer::vertex(float x, float y, float u, float v, Color c, int page)
{
    if (batches_.empty() || batches_.back().page != page || !(batches_.back().clip == clip_) ||
        batches_.back().filter != filter_) {
        batches_.push_back({page, static_cast<int>(verts_.size()), 0, clip_, filter_});
    }
    verts_.push_back({xfX_ + x * xfS_, xfY_ + y * xfS_, u, v, c});
    ++batches_.back().count;
}

void GlRenderer::image(const Region& r, float x, float y, float alpha, bool flip)
{
    if (r.tw <= 0) return; // fully transparent
    const Color c{1, 1, 1, alpha};
    // Only the visible pixels are in the atlas; mirrored, they sit as far
    // from the right edge as they were from the left.
    x += static_cast<float>(flip ? r.w - r.tx - r.tw : r.tx);
    y += static_cast<float>(r.ty);
    const float x1 = x + static_cast<float>(r.tw);
    const float y1 = y + static_cast<float>(r.th);
    const float u0 = flip ? r.u1 : r.u0; // mirrored: sample right to left
    const float u1 = flip ? r.u0 : r.u1;
    vertex(x, y, u0, r.v0, c, r.page);
    vertex(x1, y, u1, r.v0, c, r.page);
    vertex(x1, y1, u1, r.v1, c, r.page);
    vertex(x, y, u0, r.v0, c, r.page);
    vertex(x1, y1, u1, r.v1, c, r.page);
    vertex(x, y1, u0, r.v1, c, r.page);
}

void GlRenderer::tri(float x0, float y0, float x1, float y1, float x2, float y2, Color c)
{
    // Flat colour: the white texel of whichever page is bound (no batch break).
    const int page = batches_.empty() ? 0 : batches_.back().page;
    vertex(x0, y0, kWhite, kWhite, c, page);
    vertex(x1, y1, kWhite, kWhite, c, page);
    vertex(x2, y2, kWhite, kWhite, c, page);
}

void GlRenderer::quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, Color c)
{
    tri(x0, y0, x1, y1, x2, y2, c);
    tri(x0, y0, x2, y2, x3, y3, c);
}

void GlRenderer::rect(float x, float y, float w, float h, Color c)
{
    if (c.a <= 0) return;
    quad(x, y, x + w, y, x + w, y + h, x, y + h, c);
}

} // namespace smf2::render
