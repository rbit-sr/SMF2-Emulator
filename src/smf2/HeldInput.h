// Keys held down for a whole run, without a person: smf2_play --hold,
// smf2_edit's Hold buttons and trails.
//
// Written as key names joined by '+': left, right, up (jump), down, carry
// (X), e.g. "right", "right+up", "down+carry"; "none" holds nothing.
#pragma once

#include "Core.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace smf2 {

// The keys a held input can have, in the order heldName() writes them.
inline constexpr std::array<std::pair<std::string_view, bool Input::*>, 5> kHeldKeys{{
    {"left", &Input::left},
    {"right", &Input::right},
    {"up", &Input::up},
    {"down", &Input::down},
    {"carry", &Input::carry},
}};

// nullopt for an unknown key name (or an empty one, as in "right++up").
inline std::optional<Input> parseHeld(std::string_view text)
{
    Input in;
    if (text == "none" || text == "idle") return in;
    while (true) {
        const size_t plus = text.find('+');
        const auto key = std::ranges::find(kHeldKeys, text.substr(0, plus), &std::pair<std::string_view, bool Input::*>::first);
        if (key == kHeldKeys.end()) return std::nullopt;
        in.*(key->second) = true;
        if (plus == std::string_view::npos) return in;
        text.remove_prefix(plus + 1);
    }
}

// "right+up", or "none" when nothing is held.
inline std::string heldName(const Input& in)
{
    std::string out;
    for (const auto& [key, field] : kHeldKeys) {
        if (!(in.*field)) continue;
        if (!out.empty()) out += '+';
        out += key;
    }
    return out.empty() ? "none" : out;
}

inline bool anyHeld(const Input& in)
{
    return std::ranges::any_of(kHeldKeys, [&](const auto& key) { return in.*(key.second); });
}

// What the keyboard presses plus what is held.
inline Input withHeld(Input in, const Input& held)
{
    for (const auto& [key, field] : kHeldKeys) in.*field = in.*field || held.*field;
    return in;
}

inline bool sameHeld(const Input& a, const Input& b)
{
    return std::ranges::all_of(kHeldKeys, [&](const auto& key) { return a.*(key.second) == b.*(key.second); });
}

} // namespace smf2
