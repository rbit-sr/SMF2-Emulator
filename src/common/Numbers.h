// Numbers from text (command-line options, edit fields), without the C library.
#pragma once

#include <charconv>
#include <optional>
#include <string_view>
#include <system_error>

namespace smf2 {

// The whole of text as a T (an integer or floating-point type); nullopt if it
// is anything else ("", "12x", "1.5" for an int, out of range).
template <class T>
std::optional<T> parseNumber(std::string_view text)
{
    T v{};
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
    if (ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return v;
}

} // namespace smf2
