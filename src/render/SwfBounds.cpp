#include "SwfBounds.h"

#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace smf2::render {
namespace {

constexpr int kTwipsPerPixel = 20; // SWF coordinates are in twips

using Bytes = std::vector<unsigned char>;
using ByteView = std::span<const unsigned char>;

struct Box {
    double x0, y0, x1, y1;
};

void grow(std::optional<Box>& u, const Box& b)
{
    if (!u) {
        u = b;
        return;
    }
    u->x0 = std::min(u->x0, b.x0);
    u->y0 = std::min(u->y0, b.y0);
    u->x1 = std::max(u->x1, b.x1);
    u->y1 = std::max(u->y1, b.y1);
}

struct Matrix {
    double a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;

    Box apply(const Box& r) const
    {
        const std::array<std::pair<double, double>, 4> corners{{{r.x0, r.y0}, {r.x1, r.y0}, {r.x0, r.y1}, {r.x1, r.y1}}};
        Box out{1e300, 1e300, -1e300, -1e300};
        for (const auto& [cx, cy] : corners) {
            const double x = a * cx + c * cy + tx;
            const double y = b * cx + d * cy + ty;
            out.x0 = std::min(out.x0, x);
            out.y0 = std::min(out.y0, y);
            out.x1 = std::max(out.x1, x);
            out.y1 = std::max(out.y1, y);
        }
        return out;
    }

    bool operator==(const Matrix& o) const
    {
        return a == o.a && b == o.b && c == o.c && d == o.d && tx == o.tx && ty == o.ty;
    }
};

// Reads past the end yield zeros; callers check `bad` where it matters.
class Reader {
public:
    Reader(ByteView data, size_t pos, size_t end) : d_{data}, pos_{pos}, end_{std::min(end, data.size())} {}

    size_t pos() const { return pos_; }
    bool bad() const { return bad_; }
    void seek(size_t p) { pos_ = p, bit_ = 0; }

    std::uint8_t u8()
    {
        align();
        if (pos_ >= end_) return fail();
        return d_[pos_++];
    }
    std::uint16_t u16()
    {
        const unsigned lo = u8();
        return static_cast<std::uint16_t>(lo | (u8() << 8));
    }
    std::uint32_t u32()
    {
        const std::uint32_t lo = u16();
        return lo | (static_cast<std::uint32_t>(u16()) << 16);
    }
    void skipString()
    {
        while (!bad_ && u8() != 0) {}
    }

    std::uint32_t ubits(int n)
    {
        std::uint32_t v = 0;
        for (int i = 0; i < n; ++i) {
            if (pos_ >= end_) return fail();
            v = (v << 1) | ((d_[pos_] >> (7 - bit_)) & 1u);
            if (++bit_ == 8) bit_ = 0, ++pos_;
        }
        return v;
    }
    std::int32_t sbits(int n)
    {
        if (n == 0) return 0;
        const std::uint32_t v = ubits(n);
        return (v & (1u << (n - 1))) ? static_cast<std::int32_t>(v | ~((1u << n) - 1u)) // sign-extend
                                     : static_cast<std::int32_t>(v);
    }

    Box rect()
    {
        align();
        const int n = static_cast<int>(ubits(5));
        const double x0 = sbits(n), x1 = sbits(n), y0 = sbits(n), y1 = sbits(n);
        align();
        return {x0, y0, x1, y1};
    }

    Matrix matrix()
    {
        align();
        Matrix m;
        if (ubits(1)) {
            const int n = static_cast<int>(ubits(5));
            m.a = sbits(n) / 65536.0;
            m.d = sbits(n) / 65536.0;
        }
        if (ubits(1)) {
            const int n = static_cast<int>(ubits(5));
            m.b = sbits(n) / 65536.0;
            m.c = sbits(n) / 65536.0;
        }
        const int n = static_cast<int>(ubits(5));
        m.tx = sbits(n);
        m.ty = sbits(n);
        align();
        return m;
    }

    // CXFORM (no alpha) or CXFORMWITHALPHA: only skipped.
    void colorTransform(bool alpha)
    {
        align();
        const bool add = ubits(1) != 0, mult = ubits(1) != 0;
        const int n = static_cast<int>(ubits(4));
        const int terms = (add ? 1 : 0) + (mult ? 1 : 0);
        ubits(n * terms * (alpha ? 4 : 3));
        align();
    }

private:
    void align()
    {
        if (bit_) bit_ = 0, ++pos_;
    }
    std::uint8_t fail()
    {
        bad_ = true;
        return 0;
    }

    ByteView d_;
    size_t pos_;
    size_t end_;
    int bit_ = 0;
    bool bad_ = false;
};

struct Tag {
    int code;
    size_t body;
    size_t end;
};

// The tags in [pos, end), up to and including End.
std::vector<Tag> readTags(ByteView data, size_t pos, size_t end)
{
    std::vector<Tag> out;
    Reader r{data, pos, end};
    while (r.pos() + 2 <= end) {
        const unsigned h = r.u16();
        const int code = static_cast<int>(h >> 6);
        size_t len = h & 0x3f;
        if (len == 0x3f) len = r.u32();
        if (r.bad() || r.pos() + len > end) break;
        out.push_back({code, r.pos(), r.pos() + len});
        r.seek(r.pos() + len);
        if (code == 0) break;
    }
    return out;
}

struct Placement {
    int id = 0;
    Matrix m;
};

struct Character {
    enum Kind { None, Bounded, Composite } kind = None;
    Box box{};                   // Bounded: in its own space
    std::vector<Placement> parts; // Composite: everything it ever shows
};

// Everything a sprite shows on some frame (depth by depth, as each changes).
std::vector<Placement> spriteParts(ByteView data, size_t pos, size_t end)
{
    struct Slot {
        Placement p;
        bool dirty = false;
    };
    std::vector<std::pair<int, Slot>> display; // depth -> slot (few depths: linear search)
    auto at = [&display](int depth) -> Slot* {
        const auto it = std::ranges::find(display, depth, &std::pair<int, Slot>::first);
        return it == display.end() ? nullptr : &it->second;
    };
    auto remove = [&display](int depth) { std::erase_if(display, [depth](const auto& e) { return e.first == depth; }); };
    std::vector<Placement> shown;
    auto show = [&shown](const Placement& p) {
        if (std::ranges::none_of(shown, [&](const Placement& q) { return q.id == p.id && q.m == p.m; }))
            shown.push_back(p);
    };
    for (const Tag& t : readTags(data, pos, end)) {
        Reader r{data, t.body, t.end};
        switch (t.code) {
        case 1: // ShowFrame
            for (auto& [d, s] : display) {
                if (s.dirty) show(s.p);
                s.dirty = false;
            }
            break;
        case 4: { // PlaceObject
            const int id = r.u16();
            const int depth = r.u16();
            const Matrix m = r.matrix();
            remove(depth);
            display.push_back({depth, {{id, m}, true}});
            break;
        }
        case 26:   // PlaceObject2
        case 70: { // PlaceObject3
            const unsigned flags = r.u8();
            const unsigned flags2 = t.code == 70 ? r.u8() : 0u;
            const int depth = r.u16();
            if (t.code == 70 && ((flags2 & 0x08) || ((flags2 & 0x10) && (flags & 0x02)))) r.skipString(); // class name
            Slot* old = at(depth);
            const bool move = (flags & 0x01) != 0;
            Placement p;
            bool have = false;
            if (old && move) p = old->p, have = true;
            if (flags & 0x02) {
                p.id = r.u16();
                if (!move) p.m = Matrix{};
                have = true;
            }
            if (flags & 0x04) p.m = r.matrix();
            if (r.bad() || !have) break;
            if (!move) remove(depth);
            if (Slot* s = at(depth)) {
                s->p = p;
                s->dirty = true;
            } else {
                display.push_back({depth, {p, true}});
            }
            break;
        }
        case 5: // RemoveObject
            r.u16();
            remove(r.u16());
            break;
        case 28: // RemoveObject2
            remove(r.u16());
            break;
        default:
            break;
        }
    }
    return shown;
}

std::optional<std::unordered_map<int, Character>> readCharacters(ByteView data, size_t pos)
{
    std::unordered_map<int, Character> chars;
    for (const Tag& t : readTags(data, pos, data.size())) {
        Reader r{data, t.body, t.end};
        Character c;
        int id = -1;
        switch (t.code) {
        case 2:    // DefineShape
        case 22:   // DefineShape2
        case 32:   // DefineShape3
        case 83:   // DefineShape4 (ShapeBounds, which include the strokes)
        case 37: { // DefineEditText
            id = r.u16();
            c.kind = Character::Bounded;
            c.box = r.rect();
            break;
        }
        case 46:   // DefineMorphShape
        case 84: { // DefineMorphShape2
            id = r.u16();
            c.kind = Character::Bounded;
            std::optional<Box> u = r.rect();
            grow(u, r.rect());
            c.box = *u;
            break;
        }
        case 11:   // DefineText
        case 33: { // DefineText2
            id = r.u16();
            const Box b = r.rect();
            c.kind = Character::Bounded;
            c.box = r.matrix().apply(b);
            break;
        }
        case 7:    // DefineButton
        case 34: { // DefineButton2
            id = r.u16();
            if (t.code == 34) r.u8(), r.u16(); // flags, action offset
            c.kind = Character::Composite;
            while (true) {
                const unsigned flags = r.u8();
                if (flags == 0 || r.bad()) break;
                const int part = r.u16();
                r.u16(); // depth
                const Matrix m = r.matrix();
                if (flags & 0x07) c.parts.push_back({part, m}); // up, over or down (not hit test)
                if (t.code == 34) {
                    r.colorTransform(true);
                    if (flags & 0x10) break; // a filter list: not needed so far, stop here
                    if (flags & 0x20) r.u8(); // blend mode
                }
            }
            break;
        }
        case 39: { // DefineSprite
            id = r.u16();
            r.u16(); // frame count
            c.kind = Character::Composite;
            c.parts = spriteParts(data, r.pos(), t.end);
            break;
        }
        default:
            break;
        }
        if (r.bad()) return std::nullopt;
        if (id >= 0) chars[id] = std::move(c);
    }
    return chars;
}

class Bounds {
public:
    explicit Bounds(const std::unordered_map<int, Character>& chars) : chars_{chars} {}

    std::optional<Box> of(int id)
    {
        if (const auto it = done_.find(id); it != done_.end()) return it->second;
        done_[id] = std::nullopt; // a cycle (not valid SWF) shows nothing
        const auto c = chars_.find(id);
        std::optional<Box> u;
        if (c != chars_.end()) {
            if (c->second.kind == Character::Bounded) u = c->second.box;
            for (const Placement& p : c->second.parts)
                if (const auto b = of(p.id)) grow(u, p.m.apply(*b));
        }
        done_[id] = u;
        return u;
    }

private:
    const std::unordered_map<int, Character>& chars_;
    std::unordered_map<int, std::optional<Box>> done_;
};

Bytes readFile(const std::filesystem::path& path)
{
    std::ifstream in{path, std::ios::binary};
    if (!in) return {};
    return Bytes{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

} // namespace

std::unordered_map<int, SwfBox> readSwfSpriteBounds(const std::filesystem::path& swf)
{
    std::unordered_map<int, SwfBox> out;
    Bytes data = readFile(swf);
    if (data.size() < 8) return out;
    if (data[0] == 'C' && data[1] == 'W' && data[2] == 'S') {
        const std::uint32_t length = data[4] | (data[5] << 8) | (data[6] << 16) | (static_cast<std::uint32_t>(data[7]) << 24);
        int n = 0;
        char* body = stbi_zlib_decode_malloc_guesssize_headerflag(reinterpret_cast<const char*>(data.data() + 8),
                                                                  static_cast<int>(data.size() - 8),
                                                                  static_cast<int>(std::max<std::uint32_t>(length, 16)),
                                                                  &n, 1);
        if (!body) return out;
        data.resize(8);
        data.insert(data.end(), body, body + n);
        stbi_image_free(body);
    } else if (!(data[0] == 'F' && data[1] == 'W' && data[2] == 'S')) {
        return out;
    }
    // Header: frame size (RECT), frame rate, frame count; then the tags.
    Reader header{data, 8, data.size()};
    header.rect();
    header.u16();
    header.u16();
    if (header.bad()) return out;
    const auto chars = readCharacters(data, header.pos());
    if (!chars) return out;
    Bounds bounds{*chars};
    for (const auto& [id, c] : *chars) {
        if (c.kind != Character::Composite || c.parts.empty()) continue;
        if (const auto b = bounds.of(id)) out[id] = {b->x0 / kTwipsPerPixel, b->y0 / kTwipsPerPixel, b->x1 / kTwipsPerPixel, b->y1 / kTwipsPerPixel};
    }
    return out;
}

} // namespace smf2::render
