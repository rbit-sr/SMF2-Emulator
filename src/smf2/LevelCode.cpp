#include "LevelCode.h"

#include "CodeText.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <limits>
#include <ranges>

namespace smf2 {

namespace {

constexpr int kTile = 20;

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

std::vector<std::array<double, 4>> groups(std::string_view field)
{
    std::vector<std::array<double, 4>> out;
    if (field.size() <= 1) return out;
    const std::vector<double> v = codeValues(field);
    for (size_t i = 0; i < v.size(); ++i) {
        if (i % 4 == 0) out.push_back({kNaN, kNaN, kNaN, kNaN});
        out.back()[i % 4] = v[i];
    }
    return out;
}

int tiles(double px)
{
    return std::isfinite(px) ? std::max(0, static_cast<int>(px / kTile)) : 0;
}

std::vector<int> cells(std::string_view field, int cols, int rows)
{
    const std::vector<double> v = codeValues(field);
    std::vector<int> out(static_cast<size_t>(cols) * static_cast<size_t>(rows), -1);
    const auto n = std::min(out.size(), v.size());
    std::ranges::transform(v | std::views::take(n), out.begin(),
                           [](double x) { return std::isfinite(x) ? static_cast<int>(x) : -1; });
    return out;
}

// Shortest text that reads back as the same number; NaN as an empty token.
void put(std::string& s, double v)
{
    if (std::isfinite(v)) {
        std::array<char, 32> buf{};
        const auto r = std::to_chars(buf.data(), buf.data() + buf.size(), v);
        s.append(buf.data(), r.ptr);
    }
    s += ',';
}

void putCell(std::string& s, int v)
{
    if (v >= 0 || v < -1) std::format_to(std::back_inserter(s), "{}", v);
    s += ',';
}

} // namespace

int LevelCode::at(int n, int col, int row) const
{
    const int w = layerWidth(n), h = layerHeight(n);
    if (col < 0 || row < 0 || col >= w || row >= h) return -1;
    return layer(n)[static_cast<size_t>(row) * w + col];
}

void LevelCode::set(int n, int col, int row, int graphic)
{
    const int w = layerWidth(n), h = layerHeight(n);
    if (col < 0 || row < 0 || col >= w || row >= h) return;
    layer(n)[static_cast<size_t>(row) * w + col] = graphic;
}

void LevelCode::resize(int n, int cols, int rows)
{
    cols = std::max(1, cols);
    rows = std::max(1, rows);
    const int w = layerWidth(n), h = layerHeight(n);
    std::vector<int> next(static_cast<size_t>(cols) * rows, 0);
    const auto keep = static_cast<size_t>(std::min(cols, w));
    for (int r = 0; r < std::min(rows, h); ++r)
        std::ranges::copy_n(layer(n).begin() + static_cast<ptrdiff_t>(r) * w, static_cast<ptrdiff_t>(keep),
                            next.begin() + static_cast<ptrdiff_t>(r) * cols);
    layer(n) = std::move(next);
    if (header.size() < 14) header.resize(14, 0);
    if (n == 2) {
        width2 = cols;
        height2 = rows;
        header[8] = cols * kTile;
        header[9] = rows * kTile;
    } else {
        width = cols;
        height = rows;
        header[3] = cols * kTile;
        header[4] = rows * kTile;
    }
}

std::optional<LevelCode> parseLevelCodeExact(std::string_view code, std::string* error)
{
    const auto separators = std::ranges::count(code, '&');
    if (separators != 10 && separators != 12) {
        if (error) *error = std::format("a level code has 10 or 12 '&' separators, this one has {}", separators);
        return std::nullopt;
    }
    const std::vector<std::string_view> fields = codeFields(code);
    auto field = [&](size_t i) { return std::string{fields[i]}; };
    const size_t skip = separators == 12 ? 2 : 0;

    LevelCode l;
    l.name = field(0);
    l.description = field(1);
    l.author = field(2);
    l.message = field(3);
    l.hasCustomBg = skip != 0;
    if (skip) l.customBg = {field(4), field(5)};
    l.header = codeValues(fields[4 + skip]);
    if (l.header.size() < 14) {
        if (error) *error = "the level header has fewer than 14 values";
        return std::nullopt;
    }
    l.entrances = groups(fields[5 + skip]);
    l.exits = groups(fields[6 + skip]);
    l.width = tiles(l.header[3]);
    l.height = tiles(l.header[4]);
    l.width2 = tiles(l.header[8]);
    l.height2 = tiles(l.header[9]);
    l.layer1 = cells(fields[7 + skip], l.width, l.height);
    l.layer2 = cells(fields[8 + skip], l.width2, l.height2);
    return l;
}

std::string toString(const LevelCode& l)
{
    std::string s;
    s.reserve((l.layer1.size() + l.layer2.size()) * 4 + 256);
    std::format_to(std::back_inserter(s), "&{}&{}&{}&{}&", l.name, l.description, l.author, l.message);
    if (l.hasCustomBg) std::format_to(std::back_inserter(s), "{}&{}&", l.customBg[0], l.customBg[1]);
    for (const double v : l.header) put(s, v);
    s += '&';
    for (const double v : l.entrances | std::views::join) put(s, v);
    s += '&';
    for (const double v : l.exits | std::views::join) put(s, v);
    s += '&';
    for (const int v : l.layer1) putCell(s, v);
    s += '&';
    for (const int v : l.layer2) putCell(s, v);
    s += '&';
    return s;
}

LevelCode newLevelCode(int cols, int rows)
{
    cols = std::max(8, cols);
    rows = std::max(8, rows);
    LevelCode l;
    l.name = "New level";
    // Background 9, music 17, default mode 0, layer 1 at depth 3 and layer 2
    // (same size, empty) at depth 2, default layer 1: what the editor writes.
    l.header = {9, 17, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 1};
    l.width = l.width2 = 0;
    l.resize(1, cols, rows);
    l.resize(2, cols, rows);
    for (int c = 0; c < cols; ++c) {
        l.set(1, c, rows - 2, 1);
        l.set(1, c, rows - 1, 1);
    }
    // Mario enters 40 px tall: the box's top two rows above the floor (row
    // rows - 2), so he stands on it.
    l.entrances.push_back({0, 2.0 * kTile + 3, (rows - 4.0) * kTile, 1});
    return l;
}

} // namespace smf2
