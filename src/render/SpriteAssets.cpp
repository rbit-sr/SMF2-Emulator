#include "SpriteAssets.h"

#include "smf2/CodeText.h"
#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <limits>
#include <mutex>
#include <system_error>

namespace smf2::render {

namespace fs = std::filesystem;

namespace {

// The whole file (empty if it can't be read).
std::string readFile(const fs::path& file)
{
    std::ifstream in{file, std::ios::binary | std::ios::ate};
    if (!in) return {};
    const std::streamoff size = in.tellg();
    if (size <= 0) return {};
    std::string data(static_cast<size_t>(size), '\0');
    in.seekg(0);
    if (!in.read(data.data(), size)) return {};
    return data;
}

std::string lower(std::string_view s)
{
    std::string r{s};
    std::ranges::transform(r, r.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return r;
}

// Reads the number after `key` (e.g. width=" -> 20.0) from an SVG header.
bool numberAfter(std::string_view text, std::string_view key, double& out)
{
    const size_t p = text.find(key);
    if (p == std::string_view::npos) return false;
    return smf2::readNumber(text.substr(p + key.size()), out) != 0;
}

struct Box {
    double x0, y0, x1, y1;
};

// The bounds of a JPEXS shape SVG in shape space: the root size, shifted by
// the first transform's translation (-xMin, -yMin).
std::optional<Box> shapeBounds(const fs::path& svg)
{
    std::ifstream in{svg, std::ios::binary};
    if (!in) return std::nullopt;
    std::string head(1024, '\0');
    in.read(head.data(), static_cast<std::streamsize>(head.size()));
    head.resize(static_cast<size_t>(in.gcount()));

    double w = 0, h = 0;
    if (!numberAfter(head, "width=\"", w) || !numberAfter(head, "height=\"", h)) return std::nullopt;

    constexpr std::string_view kMatrix = "matrix(";
    const size_t m = head.find(kMatrix);
    if (m == std::string::npos) return std::nullopt;
    std::array<double, 6> v{};
    std::string_view rest = std::string_view{head}.substr(m + kMatrix.size());
    for (double& x : v) {
        const size_t used = smf2::readNumber(rest, x);
        if (used == 0) return std::nullopt;
        rest.remove_prefix(used);
        rest.remove_prefix(std::min(rest.find_first_not_of(", "), rest.size()));
    }
    return Box{-v[4], -v[5], -v[4] + w, -v[5] + h};
}

} // namespace

SpriteAssets::SpriteAssets(const fs::path& root) : root_{root}
{
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator{root / "sprites", ec}) {
        if (!entry.is_directory()) continue;
        // DefineSprite_<id>[_<linkage>]
        const std::string name = entry.path().filename().string();
        constexpr std::string_view kPrefix = "DefineSprite_";
        if (!name.starts_with(kPrefix)) continue;
        const size_t idStart = kPrefix.size();
        const size_t idEnd = name.find('_', idStart);
        const std::string_view idText = std::string_view{name}.substr(idStart, idEnd - idStart);
        int id = 0;
        std::from_chars(idText.data(), idText.data() + idText.size(), id); // not a number: 0, as atoi gave
        spriteIds_.push_back(id);
        const bool named = idEnd != std::string::npos;
        const std::string linkage = named ? lower(std::string_view{name}.substr(idEnd + 1)) : std::string{};
        byId_.emplace(id, SpriteInfo{id, entry.path(), named, linkage});
        if (named) byName_.emplace(linkage, SpriteInfo{id, entry.path(), true, linkage});
    }
    std::ranges::sort(spriteIds_);
    for (const int id : spriteIds_) {
        const SpriteInfo& s = byId_.at(id);
        if (!s.named) unnamed_.push_back(&s);
    }
    if (spriteIds_.empty()) return;

    // The original SWF, for exact registration points.
    std::vector<fs::path> candidates{root / "super-mario-flash-2.swf", root.parent_path() / "super-mario-flash-2.swf"};
    for (const fs::path& dir : {root.parent_path(), root}) {
        for (const auto& entry : fs::directory_iterator{dir, ec}) {
            if (entry.is_regular_file() && lower(entry.path().extension().string()) == ".swf")
                candidates.push_back(entry.path());
        }
    }
    // Only picked here (by its signature); it is read the first time a
    // registration point is asked for, which a cached atlas never does.
    for (const fs::path& swf : candidates) {
        std::ifstream in{swf, std::ios::binary};
        std::array<char, 3> head{};
        if (!in.read(head.data(), static_cast<std::streamsize>(head.size()))) continue;
        if ((head[0] == 'C' || head[0] == 'F') && head[1] == 'W' && head[2] == 'S') {
            swf_ = swf;
            break;
        }
    }
}

const std::unordered_map<int, SwfBox>& SpriteAssets::swfBounds() const
{
    std::call_once(swfRead_, [this] {
        if (!swf_.empty()) swfBounds_ = readSwfSpriteBounds(swf_);
    });
    return swfBounds_;
}

const SpriteInfo* SpriteAssets::findById(int id) const
{
    const auto it = byId_.find(id);
    return it == byId_.end() ? nullptr : &it->second;
}

std::vector<FrameAction> SpriteAssets::frameActions(const SpriteInfo& s, int frames) const
{
    std::vector<FrameAction> out(static_cast<size_t>(std::max(frames, 0)));
    const fs::path dir = root_ / "scripts" / s.dir.filename();
    std::error_code ec;
    if (!fs::exists(dir, ec)) return out;
    auto numberIn = [](std::string_view text, std::string_view call, int& n) {
        const size_t p = text.find(call);
        if (p == std::string_view::npos) return false;
        const std::string_view rest = text.substr(p + call.size());
        n = 0;
        std::from_chars(rest.data(), rest.data() + rest.size(), n);
        return n > 0;
    };
    for (int f = 1; f <= frames; ++f) {
        const std::string text = readFile(dir / std::format("frame_{}", f) / "DoAction.as");
        if (text.empty()) continue;
        FrameAction& a = out[static_cast<size_t>(f - 1)];
        int n = 0;
        if (numberIn(text, "gotoAndPlay(", n)) {
            a.gotoFrame = n;
        } else if (numberIn(text, "gotoAndStop(", n)) {
            a.gotoFrame = n;
            a.stop = true;
        }
        if (text.find("stop()") != std::string::npos) a.stop = true;
    }
    return out;
}

const SpriteInfo* SpriteAssets::find(std::string_view linkage) const
{
    const auto it = byName_.find(lower(linkage));
    return it == byName_.end() ? nullptr : &it->second;
}

int SpriteAssets::frameCount(const SpriteInfo& s) const
{
    int n = 0;
    std::error_code ec;
    while (fs::exists(s.dir / std::format("{}.png", n + 1), ec)) ++n;
    return n;
}

bool SpriteAssets::loadFrame(const SpriteInfo& s, int frame, Image& out) const
{
    // stbi_load takes a narrow path; read the bytes ourselves so any path works.
    const std::string bytes = readFile(s.dir / std::format("{}.png", frame));
    if (bytes.empty() || bytes.size() > static_cast<size_t>(std::numeric_limits<int>::max())) return false;

    int w = 0, h = 0, n = 0;
    unsigned char* px = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(bytes.data()),
                                              static_cast<int>(bytes.size()), &w, &h, &n, 4);
    if (!px) return false;
    out.w = w;
    out.h = h;
    out.rgba.assign(px, px + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    stbi_image_free(px);
    return true;
}

std::optional<Point> SpriteAssets::registration(const SpriteInfo& s, int pngW, int pngH) const
{
    if (const auto b = swfBounds().find(s.id); b != swfBounds().end()) {
        // JPEXS sizes the PNGs to whole pixels around these bounds; anything
        // further off means the SWF is not the one the assets came from.
        const SwfBox& r = b->second;
        if (std::abs((r.x1 - r.x0) - pngW) <= 1.01 && std::abs((r.y1 - r.y0) - pngH) <= 1.01)
            return Point{static_cast<int>(std::lround(r.x0)), static_cast<int>(std::lround(r.y0))};
    }

    // No SWF (or not this sprite's): the shapes just before the sprite.
    const auto it = std::ranges::lower_bound(spriteIds_, s.id);
    const int prev = it == spriteIds_.begin() ? 0 : *(it - 1);

    std::optional<Box> u;
    for (int id = prev + 1; id < s.id; ++id) {
        const fs::path svg = root_ / "shapes" / std::format("{}.svg", id);
        std::error_code ec;
        if (!fs::exists(svg, ec)) continue;
        const auto b = shapeBounds(svg);
        if (!b) continue;
        if (!u) {
            u = b;
        } else {
            u->x0 = std::min(u->x0, b->x0);
            u->y0 = std::min(u->y0, b->y0);
            u->x1 = std::max(u->x1, b->x1);
            u->y1 = std::max(u->y1, b->y1);
        }
    }
    if (!u) return std::nullopt;
    if (std::abs((u->x1 - u->x0) - pngW) > 1.01 || std::abs((u->y1 - u->y0) - pngH) > 1.01) return std::nullopt;
    return Point{static_cast<int>(std::lround(u->x0)), static_cast<int>(std::lround(u->y0))};
}

} // namespace smf2::render
