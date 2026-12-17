// tyle372: P-switch (_type 7, carryable); tyle374: switch palace switch (below).
//
// Stomped, it becomes _root.level.Pow (unless one is running already, which
// then only gets its timer reset) and plays music 11. power_up() then:
//   Mode_ai 1: re-attaches the visible tiles whose Graph_list entry differs
//              (bricks 211 <-> coins 241, 249 <-> 373, the switch-palace
//              blocks 62-65), without changing the map yet;
//   Mode_ai 2: rewrites graph and map outwards from the screen centre, eight
//              columns (rows on tall levels) each way per frame, on both layers;
//   Mode_ai 3: done. At Timer 300 it runs again (Graph_list swaps back) and
//              the clip goes once that sweep is done.
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"
#include "TileTables.h"

#include <array>

namespace smf2 {

namespace {

// Calls fn(row, col) for every tile cell on the stage, for layer L.
template <class Fn>
void forEachStageTile(const Layer& L, Fn fn)
{
    const int top = asInt(-L.clipY / kTileSize);
    const int left = asInt(-L.clipX / kTileSize);
    for (int r = top; r < top + kStageRows; ++r)
        for (int c = left; c < left + kStageCols; ++c) fn(r, c);
}

// power_up()'s rewrite of a whole layer, spreading out from the stage centre:
// kLinesPerFrame columns each way per frame (rows on levels taller than wide).
class TileSweep {
public:
    void start(const Layer* L)
    {
        if (!L) {
            axis_ = Axis::None; // _root.level2 undefined: nothing to sweep
            return;
        }
        axis_ = L->tileW <= L->tileH ? Axis::Rows : Axis::Columns;
        const int centre = axis_ == Axis::Columns ? asInt((-L->clipX + kStageCentreX) / kTileSize)
                                                  : asInt((-L->clipY + kStageCentreY) / kTileSize);
        ahead_ = centre + 1;
        behind_ = centre;
    }

    // One frame of the sweep on L; swap(row, col) rewrites a cell. Returns how
    // many of the two directions have run off the layer (2 = finished, also
    // when there is no layer).
    template <class Fn>
    int step(Layer* L, Fn swap)
    {
        if (!L || axis_ == Axis::None) return 2;
        const bool columns = axis_ == Axis::Columns;
        const int lines = columns ? L->tileW : L->tileH;
        const int across = columns ? L->tileH : L->tileW;
        auto swapLine = [&](int line) {
            for (int i = 0; i < across; ++i) {
                if (columns) swap(i, line);
                else swap(line, i);
            }
        };
        bool aheadDone = false;
        bool behindDone = false;
        for (int n = 0; n < kLinesPerFrame; ++n) {
            const int a = ahead_++;
            if (a < lines) swapLine(a);
            else aheadDone = true;
            const int b = behind_--;
            if (b > -1) swapLine(b);
            else behindDone = true;
        }
        return (aheadDone ? 1 : 0) + (behindDone ? 1 : 0);
    }

private:
    static constexpr int kLinesPerFrame = 8;
    enum class Axis { None, Columns, Rows };
    Axis axis_ = Axis::Rows;
    int ahead_ = 0;  // next column/row right of (below) the centre
    int behind_ = 0; // next one left of (above) it
};

class PSwitch final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle372");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 0;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        spd = dir;
        lr = spd >= 0 ? -1 : 1;
        slope = 0;
        type = 7;
        jump = 5;
        modeAi = 0;
        action = 0;
        timer = 0;
        frame = 2 + action;
    }

    void heldMove(int frameId) override { carriedMove(frameId, false); }

    bool eated(Entity& eater) override
    {
        if (modeAi != 0) return false;
        eater.holding = this;
        eater.holdingDelay = -300;
        eater.holdingType = 2;
        eater.holdingId = 372;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        if (Entity* c = carrier.get()) {
            c->holding = nullptr;
            carrier = nullptr;
        }
        if (dieType == 5) {
            vit = -10;
        } else {
            game().effect("Explode", x + 10 + moveX - 30, y + 10 + moveY - 17); // no sound
            vanish();
        }
        return false;
    }

protected:
    void act() override
    {
        if (carrier) return;
        Game& g = game();
        if (modeAi == 0) {
            if (!nearCamera()) {
                respawnLater(372);
                return;
            }
            mode = g.level()->defaultMode + 1;
            if (spd != dir) spd = dir *= -1;
            if (jump == 0) {
                if (spd > 0) --spd;
                else if (spd < 0) ++spd;
            } else if (spd > 4) {
                --spd;
            } else if (spd < -4) {
                ++spd;
            }
            dir = spd;
            if (vit < 10) vit += 2;
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            jump = 5;
            slope = 0;
        } else if (modeAi < 5) {
            powerUp();
            if (++timer == 30) action = 2;
            if (timer == 280 && modeAi < 4) g.sound("pow2");
            if (timer == 300 && modeAi < 4) {
                if (g.state.musicId == 11) g.startMusic(mode, true);
                modeAi = 1;
            }
            if (timer > 300 && modeAi > 2) vanish();
        }
    }

    void collide() override
    {
        if (!carrier) standardLevelCol();
    }

    void touch(Entity& obj) override
    {
        if (carrier || modeAi != 0) return;
        const double dx = x + moveX + 10 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 10 + obj.w / 2;
        if (!(dx * dx <= rx * rx)) return;
        const double dy = y + moveY + 10 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 10 + obj.h / 2;
        if (!(dy * dy < ry * ry)) return;
        if (!(obj.currentMode > 0) || obj.type != 1) return;
        Game& g = game();
        if (obj.y + obj.h <= y) {
            obj.moveY = y + moveY + 5 - (obj.y + obj.h);
            obj.vit = stompVit();
            timer = -1;
            action = 1;
            if (!g.pow) {
                if (g.state.musicId != 10) {
                    mode = g.state.musicId;
                    g.startMusic(11, true);
                }
                g.pow = this; // _name = "Pow"
                modeAi = 1;
            } else {
                if (auto* other = dynamic_cast<Actor*>(g.pow.get()); other && other->timer < 300) other->timer = 0;
                modeAi = 4;
            }
            hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
            g.sound("pow");
        } else if (obj.getObject()) {
            obj.holding = this;
            vit = 0;
            spd = 0;
            lr = dx >= 0 ? 1 : -1;
            moveX = 0;
            moveY = 0;
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = 2 + action;
        if (currentMode != mode) currentMode = mode;
    }

private:
    // Graph_list: what each graphic turns into.
    int swapped(int graph) const
    {
        if (graph < 0 || graph > 406) return kUndefinedTile;
        if (graph >= 62 && graph <= 65) return game().state.switches[static_cast<size_t>(graph - 62)];
        switch (graph) {
        case 211: return 241;
        case 241: return 211;
        case 249: return 373;
        case 373: return 249;
        default: return graph;
        }
    }
    // Col_list: Load_map()'s collision table, except four entries.
    static int collision(int graph)
    {
        if (graph < 0 || graph >= static_cast<int>(kGraphicToCollision.size())) return kUndefinedTile;
        if (graph == 84 || graph == 87 || graph == 89 || graph == 237) return 1;
        return kGraphicToCollision[static_cast<size_t>(graph)];
    }

    void swapCell(Layer& L, int py, int px)
    {
        const int gr = L.graphAt(py, px);
        if (gr == kUndefinedTile) return;
        const int to = swapped(gr);
        if (gr != to) L.setTile(py, px, to, collision(to));
    }

    void powerUp()
    {
        Game& g = game();
        if (modeAi == 1) {
            for (Layer* L : {g.level(), g.level2()}) {
                if (!L) continue;
                forEachStageTile(*L, [&](int py, int px) {
                    const int gr = L->graphAt(py, px);
                    if (gr == kUndefinedTile) return;
                    const int to = swapped(gr);
                    if (gr != to) g.attachTileAs(*L, py, px, to);
                });
            }
            modeAi = 2;
            sweep_[0].start(g.level());
            sweep_[1].start(g.level2());
        }
        if (modeAi != 2) return;
        int done = 0;
        std::array<Layer*, 2> layers{g.level(), g.level2()};
        for (size_t k = 0; k < 2; ++k) {
            Layer* L = layers[k];
            done += sweep_[k].step(L, [&](int py, int px) { swapCell(*L, py, px); });
        }
        if (done == 4) modeAi = 3;
    }

    std::array<TileSweep, 2> sweep_;
};

// tyle374: the switch palace's big switch (40x40; colour = column mod 4).
// Stomped in a level from the game (Level_ID != -1): Mario's process stops,
// music 13, the palace message opens, _root.Switch[colour] becomes the solid
// block 62 + colour, and at Timer 180 the level ends through its goal exit.
// With Level_ID -1 (a level without an id) it toggles the blocks 254 + colour
// <-> 62 + colour in place instead (power_up, as the P-switch) and goes.
class SwitchPalace final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle374");
        g.pushProcess(*this);
        claimSpawn();
        depth = g.getNextLowestDepth(0);
        timer = 0;
        carrier = nullptr;
        modeAi = 0;
        action = spawnX % 4;
        frame = action + 2;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera(20, 20)) {
            if (modeAi == 0) {
                g.level()->setGraph(spawnY, spawnX, 374);
                g.removeProcess(*this);
                depth = g.nextHighestDepth();
                g.removeClip(*this);
            }
            return;
        }
        if (modeAi == 0) return;
        if (modeAi == 1) {
            if (timer == 0 && g.cam.obj) g.removeProcess(*g.cam.obj);
            // Timers 0-9: the black message window grows (_root.Hud, visual only).
            if (timer == 10) g.effect("Text_window", 0, 0, action); // "Switch Palace" text, 254+c -> 62+c
            if (timer == 160) g.effect("Fade_in1", 0, 0);
            if (++timer == 180) {
                g.effect("Fade_out1", 0, 0);
                g.endLevel(LevelEnd::Goal);
            }
        } else if (modeAi < 6) {
            powerUp();
            if (++timer >= 30 && modeAi == 4) {
                g.removeProcess(*this);
                depth = g.nextHighestDepth();
                g.removeClip(*this);
            }
        } else if (++timer >= 30) {
            g.removeProcess(*this);
            depth = g.nextHighestDepth();
            g.removeClip(*this);
        }
    }

    void collide() override {}

    void touch(Entity& obj) override
    {
        if (modeAi != 0) return;
        const double dx = x + 20 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 20 + obj.w / 2;
        if (!(dx * dx < rx * rx)) return;
        const double dy = y + 20 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 20 + obj.h / 2;
        if (!(dy * dy < ry * ry)) return;
        if (!(obj.currentMode > 0) || obj.type != 1) return;
        Game& g = game();
        if (obj.y + obj.h <= y) {
            if (!(obj.vit >= 0)) return;
            // _Y + move_y + 5 - ...: this clip never sets move_y, so the result
            // is NaN, and Flash ignores _y = NaN when Mario applies it.
            obj.moveY = 0;
            obj.vit = stompVit();
            timer = 0;
            g.sound("pow");
            if (g.levelId() != -1) {
                obj.invincible = 0;
                obj.action = 0;
                obj.spd = 0;
                g.startMusic(13, false);
                g.state.switches[static_cast<size_t>(action)] = 62 + action;
                modeAi = 1;
            } else {
                // The original checks _root.level["pswitch" + n] but sets
                // `name` (not _name), so the check always passes.
                modeAi = 2;
            }
            frame = action + 6;
        } else {
            obj.spd = 0;
            obj.moveX = dx >= 0 ? x - (obj.x + obj.w) : x + 40 - obj.x;
        }
    }

private:
    void swapCell(Layer& L, int py, int px)
    {
        if (L.graphAt(py, px) == from_) L.setTile(py, px, to_, to_ < 100 ? kColBlock : kColEmpty); // Col_list[62..65] = 55, [254..257] = 0
    }

    void powerUp()
    {
        Game& g = game();
        if (modeAi == 2) {
            int& sw = g.state.switches[static_cast<size_t>(action)];
            if (sw == 254 + action) {
                from_ = 254 + action;
                to_ = 62 + action;
            } else {
                from_ = 62 + action;
                to_ = 254 + action;
            }
            sw = to_;
            for (Layer* L : {g.level(), g.level2()}) {
                if (!L) continue;
                forEachStageTile(*L, [&](int py, int px) {
                    if (L->graphAt(py, px) == from_) g.attachTileAs(*L, py, px, to_);
                });
            }
            modeAi = 3;
            sweep_[0].start(g.level());
            sweep_[1].start(g.level2());
        }
        if (modeAi != 3) return;
        int done = 0;
        std::array<Layer*, 2> layers{g.level(), g.level2()};
        for (size_t k = 0; k < 2; ++k) {
            Layer* L = layers[k];
            done += sweep_[k].step(L, [&](int py, int px) { swapCell(*L, py, px); });
        }
        if (done == 4) modeAi = 4;
    }

    int from_ = 0; // Valeur_1
    int to_ = 0;   // Valeur_2
    std::array<TileSweep, 2> sweep_;
};

} // namespace

std::unique_ptr<Actor> makeSwitch(Game& game, int graph)
{
    if (graph == 372) return std::make_unique<PSwitch>(game);
    if (graph == 374) return std::make_unique<SwitchPalace>(game);
    return nullptr;
}

} // namespace smf2
