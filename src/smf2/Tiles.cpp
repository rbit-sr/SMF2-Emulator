// Port of the TyleN collision objects in SMF2/scripts/frame_1/DoAction.as.
//
// Conventions: obj.layerId is the layer being tested ("obj.Layer_id"), px/py are
// tile coordinates in it. Families of near-identical tiles are expressed as
// templates over the constants that differ; the comment on each table entry
// names the original object.
#include "Tiles.h"

#include "Core.h"
#include "Entity.h"
#include "Game.h"
#include "Layer.h"

#include <array>
#include <cmath>

namespace smf2 {

namespace {

constexpr double T = kTileSize;

// ---------------------------------------------------------------------------
// Shared building blocks
// ---------------------------------------------------------------------------

// The common "land on top of tile row py" sequence.
void landOn(Entity& o, int py, bool callHitFloor = true)
{
    const Layer& L = *o.layerId;
    o.moveY = py * T + L.posY + L.vit - (o.y + o.h);
    o.vit = 0;
    o.jump = 0;
    o.slope = 0;
    o.layer = o.layerId;
    if (callHitFloor) {
        o.hitFloor();
    }
}

// Head hits the underside of tile row py.
void bumpHead(Entity& o, int py)
{
    const Layer& L = *o.layerId;
    o.moveY = py * T + T + L.posY + L.vit - o.y;
    o.vit = 0;
    o.hitRoof();
}

// Tyle1.Up_col: the corner probes push the object sideways out of the block
// instead of stopping the jump, unless it is wall-running (mode >= 50).
bool upCornerSolid(Entity& o, int px, int py)
{
    const Layer& L = *o.layerId;
    if (o.currentMode >= 50) {
        bumpHead(o, py);
        return true;
    }
    const int centre = asInt((o.x + o.moveX - L.posX - L.spd + o.w / 2) / T);
    if (o.moveY - L.vit < 0) {
        if (centre > px) {
            o.moveX = px * T + T + L.posX + L.spd - o.x;
            if (o.spd < 0) o.spd = 0;
        } else if (centre < px) {
            o.moveX = px * T + L.posX + L.spd - (o.x + o.w);
            if (o.spd > 0) o.spd = 0;
        }
    }
    return false;
}

// Side walls. If the object was already inside the tile before this frame's
// motion it is crushed (Die(3)). onTouch runs only for a real wall contact.
template <typename OnTouch>
void wallFromLeft(Entity& o, int px, int py, OnTouch onTouch)
{
    const Layer& L = *o.layerId;
    const double edge = px * T + L.posX + L.spd;
    if (o.x + o.w <= edge - L.spd) {
        onTouch(o, px, py);
        o.moveX = edge - (o.x + o.w);
        if (o.spd > 0) o.spd = 0;
    } else {
        o.die(3);
    }
}

template <typename OnTouch>
void wallFromRight(Entity& o, int px, int py, OnTouch onTouch)
{
    const Layer& L = *o.layerId;
    const double edge = px * T + T + L.posX + L.spd;
    if (o.x >= edge - L.spd) {
        onTouch(o, px, py);
        o.moveX = edge - o.x;
        if (o.spd < 0) o.spd = 0;
    } else {
        o.die(3);
    }
}

constexpr auto kNoTouch = [](Entity&, int, int) {};

// ---------------------------------------------------------------------------
// Tyle1: solid block
// ---------------------------------------------------------------------------
bool solidUpM(Entity& o, int, int py)
{
    if (o.moveY - o.layerId->vit < 0) {
        bumpHead(o, py);
        return true;
    }
    return false;
}
bool solidDown(Entity& o, int, int py)
{
    landOn(o, py);
    return true;
}
bool solidLeft(Entity& o, int px, int py)
{
    wallFromLeft(o, px, py, kNoTouch);
    return true;
}
bool solidRight(Entity& o, int px, int py)
{
    wallFromRight(o, px, py, kNoTouch);
    return true;
}

// ---------------------------------------------------------------------------
// Tyle2: platform you can jump up through
// ---------------------------------------------------------------------------
bool abovePlatformTop(const Entity& o, int py)
{
    const Layer& L = *o.layerId;
    const double top = py * T + L.posY + L.vit;
    return o.y + o.h - 1 <= top - L.vit + std::abs(o.moveX - L.spd);
}
bool platformDownM(Entity& o, int, int py)
{
    if (!abovePlatformTop(o, py)) return false;
    landOn(o, py);
    return true;
}
bool platformDown(Entity& o, int, int py)
{
    if (o.jump != 0) {
        if (!abovePlatformTop(o, py)) return false;
        landOn(o, py);
        return true;
    }
    if (o.slope == 0 || o.layer != o.layerId) {
        // Already standing: snap without the landing callback.
        if (!abovePlatformTop(o, py)) return false;
        landOn(o, py, false);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Tyle3: coin
// ---------------------------------------------------------------------------
bool coinSide(Entity& o, int px, int py)
{
    if (o.type == 1 && o.currentMode > 0) {
        o.layerId->setTile(py, px, 0, 0);
        o.game().sound("coins");
        o.game().addCoin();
    }
    return false;
}

// ---------------------------------------------------------------------------
// Floor slopes: Tyle4-11, 13-28 and the wall-run slopes 37-40
// ---------------------------------------------------------------------------
// Desc:   surface falls left to right ("19 - offset"), else rises.
// K:      horizontal pixels per pixel of height (1, 2 or 4); int() applied when K > 1.
// Off:    vertical offset of this tile's piece of a multi-tile slope.
// Slope:  value stored in obj.slope (drives sliding speed).
// WallDir: non-zero for the 45-degree slopes that can start a wall run.
template <bool Desc, int K, int Off, int Slope, int WallDir = 0>
bool floorSlope(Entity& o, int px, int py)
{
    const Layer& L = *o.layerId;
    const double rel = o.x + o.moveX + o.w / 2 - (px * T + L.posX + L.spd);
    double offset;
    if constexpr (K == 1) {
        offset = Desc ? 19 - rel : rel;
    } else {
        offset = Desc ? 19 - asInt(rel / K) : asInt(rel / K);
    }
    const double surface = py * T + L.posY + L.vit + offset + Off;
    if (o.y + o.h + o.moveY >= surface) {
        const double d = o.moveX - L.spd;
        if (o.y + o.h <= surface - L.vit + std::abs(d) + L.prevSpd) {
            o.moveY = surface - (o.y + o.h);
            o.layer = o.layerId;
            o.slope = Slope;
            if constexpr (WallDir != 0) {
                o.getOnWall(offset, WallDir);
            }
            o.jump = 0;
            if constexpr (Desc) {
                o.vit = d >= 0 ? 0 : (K == 1 ? -d : -asInt(d / K));
            } else {
                o.vit = d <= 0 ? 0 : (K == 1 ? d : asInt(d / K));
            }
            o.hitFloor();
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Steep slopes, Tyle29-34: always slide (vit = 10) and push the object downhill
// ---------------------------------------------------------------------------
template <bool Desc, int Off, bool SideClamp, int SideOff>
bool steepSlope(Entity& o, int px, int py)
{
    const Layer& L = *o.layerId;
    const double rel = o.x + o.moveX + o.w / 2 - (px * T + L.posX + L.spd);
    const double offset = (Desc ? 19 - rel : rel) * 2;
    const double surface = py * T + L.posY + L.vit + offset + Off;
    if (o.y + o.h + o.moveY >= surface) {
        const double d = o.moveX - L.spd;
        if (o.y + o.h <= surface - L.vit + (std::abs(d) + L.prevSpd) * 2) {
            o.moveY = surface - (o.y + o.h);
            o.jump = 0;
            o.layer = o.layerId;
            o.slope = Desc ? -5 : 5;
            o.vit = 10;
            if constexpr (Desc) {
                if (d > 0) o.spd = -2;
                else if (o.spd >= -3) o.spd += -2;
            } else {
                if (d < 0) o.spd = 2;
                else if (o.spd <= 3) o.spd += 2;
            }
            o.hitFloor();
            return true;
        }
    } else if constexpr (SideClamp) {
        // Below the surface line: stop the object walking into the slope's face.
        if (o.y + o.moveY + o.h > surface - offset + std::abs(o.moveX - L.spd)) {
            const double depth = o.y + o.moveY + o.h - (py * T + L.posY + L.vit);
            const double limit = px * T + L.posX + L.spd + (Desc ? 19 - asInt(depth / 2) : asInt(depth / 2)) + SideOff;
            const double centre = o.x + o.moveX + o.w / 2;
            if constexpr (Desc) {
                if (centre + o.spd > limit && o.spd > limit - centre) o.spd = limit - centre;
            } else {
                if (centre + o.spd < limit && o.spd < limit - centre) o.spd = limit - centre;
            }
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Tyle12: hurts the player on contact (muncher-style), otherwise solid
// ---------------------------------------------------------------------------
bool hurtUp(Entity& o, int, int py)
{
    const Layer& L = *o.layerId;
    if (o.moveY - L.vit < 0) {
        o.moveY = py * T + T + L.posY + L.vit - o.y;
        o.vit = 0;
        if (o.type == 1) o.die(1);
        return true;
    }
    return false;
}
bool hurtDown(Entity& o, int, int py)
{
    landOn(o, py);
    if (o.type == 1) o.die(1);
    return true;
}
void hurtTouch(Entity& o, int, int)
{
    if (o.type == 1) {
        o.die(1);
        if (o.currentMode == 0) o.moveY = 0;
    }
}
// Tyle12's walls set move_x before the hurt check, so the order differs from wallFromLeft.
bool hurtLeft(Entity& o, int px, int py)
{
    const Layer& L = *o.layerId;
    const double edge = px * T + L.posX + L.spd;
    if (o.x + o.w <= edge - L.spd) {
        o.moveX = edge - (o.x + o.w);
        hurtTouch(o, px, py);
        if (o.spd > 0) o.spd = 0;
    } else {
        o.die(3);
    }
    return true;
}
bool hurtRight(Entity& o, int px, int py)
{
    const Layer& L = *o.layerId;
    const double edge = px * T + T + L.posX + L.spd;
    if (o.x >= edge - L.spd) {
        o.moveX = edge - o.x;
        hurtTouch(o, px, py);
        if (o.spd < 0) o.spd = 0;
    } else {
        o.die(3);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Tyle35: water surface, Tyle36: vines
// ---------------------------------------------------------------------------
bool waterUpM(Entity& o, int, int)
{
    if (o.mode < 25) {
        o.mode += 25;
        if (o.currentMode < 25 && o.currentMode > 0) {
            Layer& L = *o.layerId;
            o.game().effect("Splash", o.x + o.w / 2 - 10 - L.posX + L.spd, o.y - L.posY + L.vit, 0, &L);
        }
    }
    return false;
}
bool waterDownM(Entity& o, int px, int py)
{
    if (o.currentMode > 25 && o.mode < 25) o.getOutOfWater(px, py);
    return false;
}

bool isClimbingForm(int mode)
{
    const int tens = asInt(mode / 10.0);
    return tens == 1 || tens == 3;
}
bool vineUpM(Entity& o, int px, int py)
{
    if (isClimbingForm(o.mode)) return false;
    if (isClimbingForm(o.currentMode)) {
        if (o.jump != 0 && o.jumpOff == 0) {
            o.mode += 10;
            o.layer = o.layerId;
        }
    } else {
        o.getOnVines(px, py);
    }
    return false;
}
bool vineDownM(Entity& o, int px, int)
{
    if (isClimbingForm(o.mode) || !isClimbingForm(o.currentMode)) return false;
    if (o.jump != 0 && o.jumpOff == 0) {
        const Layer& L = *o.layerId;
        const int row = asInt((o.y + o.moveY - L.posY - L.vit) / T);
        const double rowBottom = row * T + T + L.posY + L.vit;
        if (L.mapAt(row, px) == kColVine) {
            o.mode += 10;
            o.layer = o.layerId;
        } else if (o.y >= rowBottom - L.vit) {
            o.vit = 0;
            o.moveY = rowBottom - o.y;
            o.mode += 10;
            o.layer = o.layerId;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Ceiling slopes, Tyle41-52 (only the middle up-probe)
// ---------------------------------------------------------------------------
// Shape: A = 20 - r, B = r, C = 20 - int(r/2), D = int(r/2), with r the
// object's centre relative to the tile's left edge. Push is the sideways nudge
// applied when the object is already up to 2px inside the ceiling; the
// original writes the *vertical* overlap into move_x, which is kept as-is.
enum class CeilShape { A, B, C, D };

template <CeilShape Shape>
double ceilOffset(double r)
{
    if constexpr (Shape == CeilShape::A) return 20 - r;
    else if constexpr (Shape == CeilShape::B) return r;
    else if constexpr (Shape == CeilShape::C) return 20 - asInt(r / 2);
    else return asInt(r / 2);
}

template <CeilShape Shape, int Off, int Push>
bool ceilingSlope(Entity& o, int px, int py)
{
    const Layer& L = *o.layerId;
    // Already overlapping, measured without this frame's motion.
    {
        const double r = o.x + o.w / 2 - (px * T + L.posX);
        const double lim = py * T + L.posY + ceilOffset<Shape>(r) + Off;
        if (asInt((o.x + o.w / 2 - L.posX) / T) == px && o.y < lim) {
            if (lim - o.y <= 2) {
                o.moveX = (lim - o.y) * Push;
            } else {
                o.die(3);
            }
        }
    }
    const double r = o.x + o.moveX + o.w / 2 - (px * T + L.posX + L.spd);
    const double lim = py * T + L.posY + L.vit + ceilOffset<Shape>(r) + Off;
    if (o.y + o.moveY <= lim) {
        o.moveY = lim - o.y;
        if (o.vit < 0) {
            o.vit = 0;
            o.hitRoof();
        }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Exits: Tyle53 (vertical pipe), Tyle54 (horizontal pipe), Tyle57 (door)
// ---------------------------------------------------------------------------
void takeExit(Entity& o, int exitIndex)
{
    Game& g = o.game();
    const ExitEntry e = g.exitAt(exitIndex); // copy: changeMode may not touch it, but be safe
    o.changeMode(10);
    g.setExitTarget(e.levelId, e.entryId); // the level ends when the walk-in animation finishes
    if (g.cam.obj) g.cam.obj->action = e.type;
}

bool verticalPipe(Entity& o, int px, int py)
{
    if (o.type != 1) return true;
    Game& g = o.game();
    const double d = px * T - (o.x + o.moveX + o.w / 2);
    const double hw = o.w / 2;
    int e = -1;
    if (d * d < hw * hw) {
        if (g.input().up) {
            if (o.y == py * T) e = g.searchExit(px, py, 5);
        } else if (g.input().down) {
            if (o.y + o.h == py * T + T) e = g.searchExit(px, py, 4);
        }
        if (e >= 0) {
            o.x = px * T - hw;
            takeExit(o, e);
        }
    }
    return true;
}

bool horizontalPipe(Entity& o, int px, int py)
{
    if (o.type != 1) return true;
    Game& g = o.game();
    const double d = py * T - (o.y + o.h / 2);
    const double lim = 20 - o.h / 2;
    int e = -1;
    if (d * d <= lim * lim) {
        if (g.input().left) {
            if (o.x == px * T) e = g.searchExit(px, py, 8);
        } else if (g.input().right) {
            if (o.x + o.w == px * T + T) e = g.searchExit(px, py, 9);
        }
        if (e >= 0) {
            o.y = py * T + T - o.h;
            takeExit(o, e);
        }
    }
    return true;
}

bool door(Entity& o, int px, int py)
{
    const double d = px * T + 10 - (o.x + o.w / 2);
    if (d * d < 100 && o.type == 1) {
        Game& g = o.game();
        if (g.input().up && o.y + o.h == py * T + T) {
            const int e = g.searchExit(px, py, 1);
            if (e >= 0) {
                o.moveX = 0;
                o.moveY = 0;
                takeExit(o, e);
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Bumpable blocks: Tyle55 (? blocks, turn blocks, ...) and Tyle59
// ---------------------------------------------------------------------------
// Index = graphic - base. hit = Hit_box Type (what the block turns into),
// box = Box_object Type (what pops out; 0 = nothing).
constexpr std::array<int, 14> kBlock55Hit = {1, 0, 0, 0, 0, 0, 0, 2, 3, 4, 5, 6, 7, 8};
constexpr std::array<int, 14> kBlock55Box = {0, 1, 2, 3, 4, 5, 6, 2, 4, 3, 5, 0, 7, 8};
constexpr std::array<int, 8> kBlock59Hit = {9, 11, 11, 11, 11, 11, 11, 11};
constexpr std::array<int, 8> kBlock59Box = {0, 1, 2, 3, 4, 5, 6, 8};

enum class Bumper { Head, Shell };

template <size_t N>
void bumpBlock(Entity& o, int px, int py, int base, const std::array<int, N>& hit,
               const std::array<int, N>& box, bool explodable, Bumper by)
{
    Layer& L = *o.layerId;
    Game& g = o.game();
    L.setMap(py, px, 1); // solid while the bump animation plays; graph is restored by Hit_box
    const int idx = L.graphAt(py, px) - base;
    if (idx < 0 || idx >= static_cast<int>(N)) return;
    int hitType = hit[static_cast<size_t>(idx)];
    bool shatter = false;
    if (explodable && hitType == 9) {
        // Brick: big Mario (not suits 1/6) breaks it with his head; a shell always does.
        const int suit = g.state.marioSuit;
        if (by == Bumper::Shell || (suit != 1 && suit != 6 && o.currentMode < 50)) {
            hitType = 10;
            shatter = true;
        }
    }
    g.spawnHitBox(L, px, py, hitType); // attached before the pieces, as in the original
    if (shatter) {
        g.effect("explode3", px * T, py * T, 0, &L);
        g.sound("mole_out");
    }
    if (box[static_cast<size_t>(idx)] > 0) g.spawnBoxObject(L, px, py, box[static_cast<size_t>(idx)]);
}

template <int Base, size_t N, const std::array<int, N>& Hit, const std::array<int, N>& Box, bool Explodable>
bool blockUpM(Entity& o, int px, int py)
{
    if (o.moveY - o.layerId->vit < 0) {
        if (o.type < 4 && o.game().checkIfInScreen(*o.layerId, px, py)) {
            bumpBlock(o, px, py, Base, Hit, Box, Explodable, Bumper::Head);
        }
        bumpHead(o, py);
        return true;
    }
    return false;
}

template <int Base, size_t N, const std::array<int, N>& Hit, const std::array<int, N>& Box, bool Explodable>
bool blockLeft(Entity& o, int px, int py)
{
    wallFromLeft(o, px, py, [](Entity& ob, int x, int y) {
        if (ob.type == 2 && ob.moveX > 6 && ob.game().checkIfInScreen(*ob.layerId, x, y)) {
            bumpBlock(ob, x, y, Base, Hit, Box, Explodable, Bumper::Shell);
        }
    });
    return true;
}

template <int Base, size_t N, const std::array<int, N>& Hit, const std::array<int, N>& Box, bool Explodable>
bool blockRight(Entity& o, int px, int py)
{
    wallFromRight(o, px, py, [](Entity& ob, int x, int y) {
        if (ob.type == 2 && ob.moveX < -6 && ob.game().checkIfInScreen(*ob.layerId, x, y)) {
            bumpBlock(ob, x, y, Base, Hit, Box, Explodable, Bumper::Shell);
        }
    });
    return true;
}

// ---------------------------------------------------------------------------
// Tyle56: instant death (lava). Tyle58: solid from below, crushes from inside.
// ---------------------------------------------------------------------------
void killNow(Entity& o)
{
    o.moveY = 0;
    o.moveX = 0;
    o.die(4);
}
bool lavaUp(Entity& o, int, int py)
{
    const Layer& L = *o.layerId;
    if (o.y > py * T + T + L.posY + L.vit - L.vit) killNow(o);
    return false;
}
bool lavaDown(Entity& o, int, int py)
{
    const Layer& L = *o.layerId;
    if (o.y + o.h > py * T + L.posY + L.vit - L.vit) killNow(o);
    return true;
}
bool lavaLeft(Entity& o, int px, int)
{
    const Layer& L = *o.layerId;
    if (o.x + o.w > px * T + L.posX + L.spd - L.spd) killNow(o);
    return true;
}
bool lavaRight(Entity& o, int px, int)
{
    const Layer& L = *o.layerId;
    if (o.x < px * T + T + L.posX + L.spd - L.spd) killNow(o);
    return true;
}

bool ceilingOnlyUpM(Entity& o, int, int py)
{
    const Layer& L = *o.layerId;
    const double bottom = py * T + T + L.posY + L.vit;
    o.vit = 0;
    if (o.moveY - L.vit < 0) o.hitRoof();
    o.moveY = bottom - o.y;
    return true;
}
bool crushIfInside(Entity& o, int px, int py)
{
    const Layer& L = *o.layerId;
    const int cx = asInt((o.x + o.w / 2 - L.posX) / T);
    const int cy = asInt((o.y - L.posY) / T);
    if (cx == px && cy == py) o.die(3);
    return false;
}

// ---------------------------------------------------------------------------
// The table
// ---------------------------------------------------------------------------
using H = TileHandlers;

constexpr H kSolid{solidUpM, upCornerSolid, solidDown, solidDown, solidLeft, solidRight};

const std::array<TileHandlers, 60> kTiles = [] {
    std::array<TileHandlers, 60> t{};
    t[1] = kSolid;
    t[2] = H{nullptr, nullptr, platformDownM, platformDown, nullptr, nullptr};
    t[3] = H{nullptr, nullptr, nullptr, nullptr, coinSide, coinSide};

    // 45 degrees, 1 tile
    t[4] = H{nullptr, nullptr, floorSlope<true, 1, 0, -10>};
    t[5] = H{nullptr, nullptr, floorSlope<true, 1, -20, -10>};
    t[6] = H{nullptr, nullptr, floorSlope<false, 1, 0, 10>};
    t[7] = H{nullptr, nullptr, floorSlope<false, 1, -20, 10>};
    // 2:1
    t[8] = H{nullptr, nullptr, floorSlope<true, 2, 0, -8>};
    t[9] = H{nullptr, nullptr, floorSlope<true, 2, -20, -8>};
    t[10] = H{nullptr, nullptr, floorSlope<true, 2, -10, -8>};
    t[11] = H{nullptr, nullptr, floorSlope<true, 2, -30, -8>};
    t[12] = H{hurtUp, hurtUp, hurtDown, hurtDown, hurtLeft, hurtRight};
    t[13] = H{nullptr, nullptr, floorSlope<false, 2, 10, 8>};
    t[14] = H{nullptr, nullptr, floorSlope<false, 2, -10, 8>};
    t[15] = H{nullptr, nullptr, floorSlope<false, 2, 0, 8>};
    t[16] = H{nullptr, nullptr, floorSlope<false, 2, -20, 8>};
    // 4:1
    t[17] = H{nullptr, nullptr, floorSlope<true, 4, 0, -6>};
    t[18] = H{nullptr, nullptr, floorSlope<true, 4, -20, -6>};
    t[19] = H{nullptr, nullptr, floorSlope<true, 4, -5, -6>};
    t[20] = H{nullptr, nullptr, floorSlope<true, 4, -25, -6>};
    t[21] = H{nullptr, nullptr, floorSlope<true, 4, -10, -6>};
    t[22] = H{nullptr, nullptr, floorSlope<true, 4, -15, -6>};
    t[23] = H{nullptr, nullptr, floorSlope<false, 4, 15, 6>};
    t[24] = H{nullptr, nullptr, floorSlope<false, 4, -5, 6>};
    t[25] = H{nullptr, nullptr, floorSlope<false, 4, 10, 6>};
    t[26] = H{nullptr, nullptr, floorSlope<false, 4, -10, 6>};
    t[27] = H{nullptr, nullptr, floorSlope<false, 4, 5, 6>};
    t[28] = H{nullptr, nullptr, floorSlope<false, 4, 0, 6>};
    // steep 1:2
    t[29] = H{nullptr, nullptr, steepSlope<true, 0, true, 0>};
    t[30] = H{nullptr, nullptr, steepSlope<true, -20, true, -10>};
    t[31] = H{nullptr, nullptr, steepSlope<true, -40, false, 0>};
    t[32] = H{nullptr, nullptr, steepSlope<false, 0, true, 0>};
    t[33] = H{nullptr, nullptr, steepSlope<false, -20, true, 10>};
    t[34] = H{nullptr, nullptr, steepSlope<false, -40, false, 0>};

    t[35] = H{waterUpM, nullptr, waterDownM};
    t[36] = H{vineUpM, nullptr, vineDownM};
    // 45 degree slopes that can start a wall run
    t[37] = H{nullptr, nullptr, floorSlope<true, 1, 0, -10, 1>};
    t[38] = H{nullptr, nullptr, floorSlope<true, 1, -20, -10, 1>};
    t[39] = H{nullptr, nullptr, floorSlope<false, 1, 0, 10, -1>};
    t[40] = H{nullptr, nullptr, floorSlope<false, 1, -20, 10, -1>};

    t[41] = H{ceilingSlope<CeilShape::A, 0, 1>};
    t[42] = H{ceilingSlope<CeilShape::A, 20, 1>};
    t[43] = H{ceilingSlope<CeilShape::B, 1, -1>};
    t[44] = H{ceilingSlope<CeilShape::B, 21, -1>};
    t[45] = H{ceilingSlope<CeilShape::C, 0, 2>};
    t[46] = H{ceilingSlope<CeilShape::C, 20, 2>};
    t[47] = H{ceilingSlope<CeilShape::C, -10, 2>};
    t[48] = H{ceilingSlope<CeilShape::C, 10, 2>};
    t[49] = H{ceilingSlope<CeilShape::D, 11, -2>};
    t[50] = H{ceilingSlope<CeilShape::D, 31, -2>};
    t[51] = H{ceilingSlope<CeilShape::D, 1, -2>};
    t[52] = H{ceilingSlope<CeilShape::D, 21, -2>};

    t[53] = H{nullptr, nullptr, nullptr, nullptr, verticalPipe, nullptr};
    t[54] = H{nullptr, nullptr, nullptr, nullptr, horizontalPipe, nullptr};
    t[55] = H{blockUpM<55, 14, kBlock55Hit, kBlock55Box, false>, upCornerSolid, solidDown, solidDown,
              blockLeft<55, 14, kBlock55Hit, kBlock55Box, false>,
              blockRight<55, 14, kBlock55Hit, kBlock55Box, false>};
    t[56] = H{lavaUp, lavaUp, lavaDown, lavaDown, lavaLeft, lavaRight};
    t[57] = H{nullptr, nullptr, nullptr, nullptr, door, door};
    t[58] = H{ceilingOnlyUpM, nullptr, solidDown, solidDown, crushIfInside, crushIfInside};
    t[59] = H{blockUpM<385, 8, kBlock59Hit, kBlock59Box, true>, upCornerSolid, solidDown, solidDown,
              blockLeft<385, 8, kBlock59Hit, kBlock59Box, true>,
              blockRight<385, 8, kBlock59Hit, kBlock59Box, true>};
    return t;
}();

} // namespace

const TileHandlers* tileHandlers(int collisionId)
{
    if (collisionId <= 0 || collisionId >= static_cast<int>(kTiles.size())) {
        return nullptr;
    }
    return &kTiles[static_cast<size_t>(collisionId)];
}

int blockContents(int graph)
{
    if (graph >= 55 && graph < 55 + static_cast<int>(kBlock55Box.size())) return kBlock55Box[static_cast<size_t>(graph - 55)];
    if (graph >= 385 && graph < 385 + static_cast<int>(kBlock59Box.size())) return kBlock59Box[static_cast<size_t>(graph - 385)];
    return 0;
}

} // namespace smf2
