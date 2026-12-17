// Tile collision handlers: the Tyle1..Tyle59 objects from the main timeline.
#pragma once

namespace smf2 {

class Entity;

// One handler per probe direction, called as handler(obj, tileX, tileY).
// "M" variants are the middle probe (the object's centre column); the others
// are the edge probes. A null entry means the tile ignores that direction.
// Returns what the original handler returns (true when it collided).
using TileFn = bool (*)(Entity& obj, int px, int py);

struct TileHandlers {
    TileFn upM = nullptr;   // Up_col_m
    TileFn up = nullptr;    // Up_col
    TileFn downM = nullptr; // Down_col_m
    TileFn down = nullptr;  // Down_col
    TileFn left = nullptr;  // Left_col (probe on the object's right side, moving into a tile's left face)
    TileFn right = nullptr; // Right_col
};

// Collision ids (Col_list values, the number of the Tyle handler) that object
// scripts test or write directly.
inline constexpr int kColEmpty = 0;
inline constexpr int kColSolid = 1;  // Tyle1
inline constexpr int kColWater = 35; // Tyle35: water
inline constexpr int kColVine = 36;  // Tyle36: climbable vine
inline constexpr int kColBlock = 55; // Tyle55: bumpable block (? blocks, turn blocks)
inline constexpr int kColLava = 56;  // Tyle56: instant death

// Handlers for a collision id, or nullptr if the id has none (0, undefined,
// or any id above 59, such as 371).
const TileHandlers* tileHandlers(int collisionId);

// What a bumpable block (graphics 55-68 and 385-392) releases when hit: its
// Box_object Type (1 coin, 2 mushroom, 3 flower, 4 feather, 5 star, 6 Yoshi
// egg, ...; the clip's frame is the type + 1), or 0 for nothing.
int blockContents(int graph);

} // namespace smf2
