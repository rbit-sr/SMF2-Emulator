#include "CodeText.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <limits>
#include <ranges>

namespace smf2 {

namespace {

bool isSpace(char c)
{
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

} // namespace

size_t readNumber(std::string_view text, double& out)
{
    const auto start = std::ranges::find_if_not(text, isSpace);
    std::string_view rest{start, text.end()};
    bool negative = false;
    if (!rest.empty() && (rest.front() == '+' || rest.front() == '-')) {
        negative = rest.front() == '-';
        rest.remove_prefix(1);
    }
    // from_chars takes its own '-'; a second sign is not a number.
    if (rest.empty() || rest.front() == '+' || rest.front() == '-') return 0;
    auto format = std::chars_format::general;
    if (rest.size() > 2 && rest[0] == '0' && (rest[1] == 'x' || rest[1] == 'X')) {
        format = std::chars_format::hex;
        rest.remove_prefix(2);
    }
    double v = 0;
    const auto [end, ec] = std::from_chars(rest.data(), rest.data() + rest.size(), v, format);
    if (ec != std::errc{}) return 0;
    out = negative ? -v : v;
    return static_cast<size_t>(end - text.data());
}

double codeNumber(std::string_view token)
{
    double v = 0;
    if (token.empty() || readNumber(token, v) != token.size()) return std::numeric_limits<double>::quiet_NaN();
    return v;
}

std::vector<double> codeValues(std::string_view field)
{
    std::vector<double> out;
    for (const auto piece : field | std::views::split(',')) out.push_back(codeNumber({piece.begin(), piece.end()}));
    if (!out.empty()) out.pop_back(); // the piece after the last comma
    return out;
}

std::vector<std::string_view> codeFields(std::string_view code)
{
    std::vector<std::string_view> out;
    for (const auto piece : code | std::views::split('&')) out.emplace_back(piece.begin(), piece.end());
    // The first piece comes before the first '&', the last after the last one.
    if (out.size() < 2) return {};
    return {out.begin() + 1, out.end() - 1};
}

} // namespace smf2
