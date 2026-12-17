#include "LevelData.h"

#include "CodeText.h"
#include "Layer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <ranges>
#include <string_view>

namespace smf2 {

namespace {

// A parsed AS2 literal: a number or a (possibly nested) array.
struct Value {
    bool isList = false;
    double number = 0;
    std::vector<Value> items;
};

class Parser {
public:
    explicit Parser(std::string_view s, size_t pos) : s_{s}, i_{pos} {}

    bool parseValue(Value& out)
    {
        skipSpace();
        if (consume("new Array(")) return parseList(')', out);
        if (consume("[")) return parseList(']', out);
        return parseNumber(out);
    }

private:
    bool parseList(char close, Value& out)
    {
        out.isList = true;
        skipSpace();
        const std::string_view closing{&close, 1};
        if (consume(closing)) return true;
        while (true) {
            Value item;
            if (!parseValue(item)) return false;
            out.items.push_back(std::move(item));
            skipSpace();
            if (consume(",")) continue;
            return consume(closing);
        }
    }

    bool parseNumber(Value& out)
    {
        skipSpace();
        const size_t used = readNumber(s_.substr(i_), out.number);
        i_ += used;
        return used != 0;
    }

    void skipSpace()
    {
        while (i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_]))) ++i_;
    }

    bool consume(std::string_view lit)
    {
        if (s_.substr(i_).starts_with(lit)) {
            i_ += lit.size();
            return true;
        }
        return false;
    }

    std::string_view s_;
    size_t i_;
};

// Position just after "name =" at the start of a line, or npos.
size_t findAssignment(std::string_view src, std::string_view name)
{
    constexpr std::string_view kBlank = " \t";
    size_t lineStart = 0;
    while (lineStart < src.size()) {
        const size_t i = std::min(src.find_first_not_of(kBlank, lineStart), src.size());
        if (src.substr(i).starts_with(name)) {
            const size_t j = std::min(src.find_first_not_of(kBlank, i + name.size()), src.size());
            if (j < src.size() && src[j] == '=' && (j + 1 >= src.size() || src[j + 1] != '=')) return j + 1;
        }
        const size_t nl = src.find('\n', lineStart);
        if (nl == std::string_view::npos) break;
        lineStart = nl + 1;
    }
    return std::string_view::npos;
}

bool readValue(std::string_view src, std::string_view name, Value& out, std::string* error)
{
    const size_t pos = findAssignment(src, name);
    if (pos == std::string_view::npos) {
        if (error) *error = std::format("missing {}", name);
        return false;
    }
    out = Value{};
    Parser p{src, pos};
    if (!p.parseValue(out)) {
        if (error) *error = std::format("could not parse {}", name);
        return false;
    }
    return true;
}

template <typename T>
std::vector<T> collect(auto&& range)
{
    std::vector<T> out;
    std::ranges::copy(range, std::back_inserter(out));
    return out;
}

std::vector<double> toNumbers(const Value& v)
{
    return collect<double>(v.items | std::views::transform([](const Value& item) {
                               return item.isList ? 0 : item.number;
                           }));
}

std::vector<std::vector<double>> toRows(const Value& v)
{
    return collect<std::vector<double>>(v.items | std::views::transform(toNumbers));
}

std::vector<std::vector<int>> toIntRows(const Value& v)
{
    auto toInts = [](const Value& row) {
        return collect<int>(row.items | std::views::transform([](const Value& cell) {
                                return cell.isList ? -1 : static_cast<int>(cell.number);
                            }));
    };
    return collect<std::vector<int>>(v.items | std::views::transform(toInts));
}

std::string readStringLiteral(std::string_view src, std::string_view name)
{
    size_t i = findAssignment(src, name);
    if (i == std::string_view::npos) return {};
    while (i < src.size() && src[i] != '"' && src[i] != '\n') ++i;
    if (i >= src.size() || src[i] != '"') return {};
    std::string out;
    for (++i; i < src.size() && src[i] != '"'; ++i) {
        if (src[i] == '\\' && i + 1 < src.size()) {
            ++i;
            out += src[i] == 'n' ? '\n' : src[i];
        } else {
            out += src[i];
        }
    }
    return out;
}

} // namespace

std::optional<LevelData> parseLevelScript(std::string_view source, std::string* error)
{
    LevelData d;
    Value v;

    if (!readValue(source, "Layer_1_Param", v, error)) return std::nullopt;
    d.layer1Param = toNumbers(v);
    if (d.layer1Param.size() < 9) {
        if (error) *error = "Layer_1_Param has fewer than 9 entries";
        return std::nullopt;
    }
    if (!readValue(source, "Cam_Param", v, error)) return std::nullopt;
    d.camParam = toNumbers(v);
    if (d.camParam.size() < 5) {
        if (error) *error = "Cam_Param has fewer than 5 entries";
        return std::nullopt;
    }
    if (!readValue(source, "Entry_Param", v, error)) return std::nullopt;
    d.entryParam = toRows(v);
    if (!readValue(source, "Exit_Param", v, error)) return std::nullopt;
    d.exitParam = toRows(v);
    if (!readValue(source, "Layer_1", v, error)) return std::nullopt;
    d.layer1 = toIntRows(v);

    if (findAssignment(source, "Layer_2_Param") != std::string_view::npos) {
        if (!readValue(source, "Layer_2_Param", v, error)) return std::nullopt;
        d.layer2Param = toNumbers(v);
        if (!readValue(source, "Layer_2", v, error)) return std::nullopt;
        d.layer2 = toIntRows(v);
    }
    d.textBox = readStringLiteral(source, "_root.Text_Box");
    return d;
}

std::optional<LevelData> loadLevelFromScripts(const std::filesystem::path& scriptsDir, int levelId,
                                              std::string* error)
{
    namespace fs = std::filesystem;
    const std::string suffix = std::format("_Level_{}", levelId);
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator{scriptsDir, ec}) {
        const std::string name = entry.path().filename().string();
        if (!entry.is_directory() || !name.ends_with(suffix)) continue;
        std::ifstream in{entry.path() / "frame_1" / "DoAction.as", std::ios::binary};
        if (!in) break;
        const std::string source{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
        std::string parseError;
        auto data = parseLevelScript(source, &parseError);
        if (!data && error) *error = std::format("{}: {}", name, parseError);
        if (data) data->levelId = levelId;
        return data;
    }
    if (error) {
        *error = ec ? std::format("cannot read {}: {}", scriptsDir.string(), ec.message())
                    : std::format("no Level_{} script under {}", levelId, scriptsDir.string());
    }
    return std::nullopt;
}

namespace {

std::vector<std::vector<double>> codeGroups(std::string_view field)
{
    std::vector<std::vector<double>> rows;
    if (field.size() <= 1) return rows; // Sub_String.length > 1
    const std::vector<double> v = codeValues(field);
    for (size_t i = 0; i < v.size(); ++i) {
        if (i % 4 == 0) rows.emplace_back(4, std::numeric_limits<double>::quiet_NaN());
        rows.back()[i % 4] = v[i];
    }
    return rows;
}

int codeTile(double v)
{
    return std::isnan(v) ? -1 : static_cast<int>(v);
}

std::vector<std::vector<int>> codeLayer(std::string_view field, double heightPx, double widthPx)
{
    const int rows = std::max(0, static_cast<int>(heightPx / kTileSize));
    const int cols = std::max(0, static_cast<int>(widthPx / kTileSize));
    const std::vector<double> v = codeValues(field);
    std::vector<std::vector<int>> out(static_cast<size_t>(rows), std::vector<int>(static_cast<size_t>(cols), -1));
    auto tiles = out | std::views::join;
    const auto n = std::min(v.size(), static_cast<size_t>(rows) * static_cast<size_t>(cols));
    std::ranges::transform(v | std::views::take(n), tiles.begin(), codeTile);
    return out;
}

} // namespace

std::optional<LevelData> parseLevelCode(std::string_view code, std::string* error)
{
    const auto separators = std::ranges::count(code, '&');
    if (separators != 10 && separators != 12) {
        if (error) *error = std::format("a level code has 10 or 12 '&' separators, this one has {}", separators);
        return std::nullopt;
    }
    const std::vector<std::string_view> fields = codeFields(code);
    auto field = [&](size_t id) { return std::string{fields[id]}; };
    const size_t skip = separators == 12 ? 2 : 0;

    LevelData d;
    d.name = field(0);
    d.description = field(1);
    d.author = field(2);
    d.textBox = field(3);
    if (skip) d.customBg = {field(4), field(5)};

    const std::vector<double> h = codeValues(fields[4 + skip]);
    if (h.size() < 14) {
        if (error) *error = "the level header has fewer than 14 values";
        return std::nullopt;
    }
    const std::vector<std::vector<double>> entrances = codeGroups(fields[5 + skip]);
    const std::vector<std::vector<double>> exits = codeGroups(fields[6 + skip]);
    d.layer1 = codeLayer(fields[7 + skip], h[4], h[3]);
    d.layer2 = codeLayer(fields[8 + skip], h[9], h[8]);

    // The Custom clip.
    d.layer1Param = {h[0], h[1], h[4], h[3], 0, 0, h[2], h[13], h[7]};
    d.layer2Param = {0, 0, h[9], h[8], h[10], h[11], 0, 1, h[12]};
    d.camParam = {1, 0, 0, h[3] / 2, h[4] / 2};
    d.entryParam = entrances;
    d.switches = std::array<int, 4>{254, 255, 256, 257};
    // Set_exit(): exit kinds 1..6 are a door, a door, and pipes down/up/left/right.
    static constexpr std::array kExitTile{0, 248, 249, 53, 53, 54, 54};
    static constexpr std::array kExitType{0, 1, 1, 4, 5, 9, 8};
    for (const auto& e : exits) {
        const int x = codeTile(e[0]);
        const int y = codeTile(e[1]);
        const int kind = codeTile(e[2]);
        if (kind < 0 || kind > 6) continue;
        if (y >= 0 && y < static_cast<int>(d.layer1.size()) && x >= 0 &&
            x < static_cast<int>(d.layer1[static_cast<size_t>(y)].size()))
            d.layer1[static_cast<size_t>(y)][static_cast<size_t>(x)] = kExitTile[static_cast<size_t>(kind)];
        d.exitParam.push_back({e[0], e[1], static_cast<double>(kExitType[static_cast<size_t>(kind)]), -1, e[3]});
    }
    d.levelId = -1;
    return d;
}

std::optional<LevelData> loadLevelCodeFile(const std::filesystem::path& file, std::string* error)
{
    std::ifstream in{file, std::ios::binary};
    if (!in) {
        if (error) *error = std::format("cannot open {}", file.string());
        return std::nullopt;
    }
    const std::string text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    constexpr std::string_view kSpace = " \t\r\n";
    std::string_view code{text};
    code.remove_prefix(std::min(code.find_first_not_of(kSpace), code.size()));
    code.remove_suffix(code.size() - std::min(code.find_last_not_of(kSpace) + 1, code.size()));
    return parseLevelCode(code, error);
}

} // namespace smf2
