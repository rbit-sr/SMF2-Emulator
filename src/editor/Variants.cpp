#include "editor/Variants.h"

#include <algorithm>
#include <array>

namespace smf2::editor {

namespace {

// Feather: Box_object Type 4.
constexpr int kFeather = 4;

struct ColumnObject {
    int graph;
    int period; // the variant is the column mod this
    std::array<Variant, 4> variants;
};

// From the objects' frame-1 scripts. Objects 358 and 359 also set Mode_ai from
// the column, but nothing reads it, so they are not here.
constexpr std::array kColumnObjects{std::to_array<ColumnObject>({
    // Rotating things: angle += Mode_ai, +n on even columns (clockwise on
    // screen, y pointing down), -n on odd ones.
    {302, 2, {{{"cw", 0, "turns clockwise"}, {"ccw", 0, "turns counter-clockwise"}}}},
    {356, 2, {{{"cw", 0, "turns clockwise"}, {"ccw", 0, "turns counter-clockwise"}}}},
    {345, 2, {{{"cw", 0, "turns clockwise"}, {"ccw", 0, "turns counter-clockwise"}}}},
    {340, 2, {{{"cw", 0, "circles clockwise"}, {"ccw", 0, "circles counter-clockwise"}}}},
    // Patrols: Mode_ai 0 sideways, 1 up and down.
    {350, 2, {{{"<>", 0, "swims left and right"}, {"^v", 0, "swims up and down"}}}},
    {352, 2, {{{"<>", 0, "swims left and right"}, {"^v", 0, "swims up and down"}}}},
    {357, 2, {{{"<>", 0, "moves left and right"}, {"^v", 0, "moves up and down"}}}},
    {379, 2, {{{"^", 0, "leaps out of the water"}, {"~", 0, "hops along the surface"}}}},
    // Super Koopas: Mode_ai 9 (odd columns) has a cape and drops a feather.
    {326, 2, {{{"", 0, "no cape"}, {"", kFeather, "has a cape: drops a feather when stomped"}}}},
    {337, 2, {{{"", 0, "no cape"}, {"", kFeather, "has a cape: drops a feather when stomped"}}}},
    // A different picture for each variant.
    {322, 2, {{{"", 0, "jumps and claps when Mario is 3 tiles above"}, {"", 0, "hops towards Mario"}}}},
    {323, 2, {{{"", 0, "pitches baseballs"}, {"", 0, "kicks footballs"}}}},
    {327, 2, {{{"", 0, "walks"}, {"", 0, "starts sliding on its belly (down slopes), then walks"}}}},
    {348, 2, {{{"", 0, "a spark"}, {"", 0, "a fuzzy"}}}},
    {360, 2, {{{"", 0, "a stone log floating on water"}, {"", 0, "a grass island floating on water"}}}},
    {362, 2, {{{"", 0, "carries a Hammer Bro"}, {"", 0, "carries nothing"}}}},
    {365, 2, {{{"", 0, "Big Boo"}, {"", 0, "Banzai Bill (flies left; can be stomped)"}}}},
    {366, 2, {{{"", 0, "a spiked ball drifting in water"}, {"", 0, "a Porcupuffer chasing Mario in water"}}}},
    {374, 4,
     {{{"", 0, "green: makes the green switch blocks solid"},
       {"", 0, "yellow: makes the yellow switch blocks solid"},
       {"", 0, "red: makes the red switch blocks solid"},
       {"", 0, "blue: makes the blue switch blocks solid"}}}},
    {378, 3,
     {{{"", 0, "G1: Bullet Bills from the sides of the screen"},
       {"", 0, "G2: Super Koopas from the sides of the screen"},
       {"", 0, "G3: jumping fish from below"}}}},
    {380, 3,
     {{{"", 0, "A1: the screen scrolls up"},
       {"", 0, "A2: the screen scrolls right"},
       {"", 0, "A3: layer 2 bobs up and down"}}}},
    {384, 3,
     {{{"", 0, "A4: the screen scrolls right, bobbing up and down"},
       {"", 0, "A5: the screen scrolls right, now and then up or down"},
       {"", 0, "A6: layer 2 rises back to y 0"}}}},
})};

} // namespace

const Variant* columnVariant(int g, int column)
{
    const auto o = std::ranges::find(kColumnObjects, g, &ColumnObject::graph);
    if (o == kColumnObjects.end()) return nullptr;
    const int v = (column % o->period + o->period) % o->period;
    return &o->variants[static_cast<size_t>(v)];
}

} // namespace smf2::editor
