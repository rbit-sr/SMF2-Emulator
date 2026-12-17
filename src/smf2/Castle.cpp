// Castle enemies:
//   tyle346  Lava bubble: jumps out of the lava every 10 frames (no tile collision)
//   tyle349  Thwomp-like block (30x40): drops when Mario is near, rises back
//   tyle343  Dry Bones: collapses when stomped and gets back up
//   tyle344  Dry Bones variant that turns to face Mario and pauses to shake
//   tyle347  Hopper: jumps back and forth every 20 frames on the ground
//   tyle368  Rolling spike ball: explodes on contact with an invincible Mario
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>
#include <algorithm>

namespace smf2 {

namespace {

class LavaBubble final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle346");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            depth = g.getNextLowestDepth(0);
        }
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = -12;
        spd = 0;
        dir = 0;
        lr = -1;
        type = 11;
        jump = asInt(y + 20);
        action = 1;
        i_ = -1;
        timer = 0;
        frame = action + 1;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action = 3;
            step();
            becomeDead();
        } else if (dieType == 2) {
            spawnCoin(g, x + 10 + moveX - 7, y + 10 + moveY - 10);
            vanish();
        } else if (dieType != 5) {
            g.effect("Explode", x + 10 + moveX - 30, y + 10 + moveY - 17); // no sound
            vanish();
        }
        currentMode = 0;
        return false;
    }

protected:
    void act() override
    {
        if (!nearCamera()) {
            depth = game().getDepth(0);
            respawnLater(346);
            return;
        }
        i_ = (i_ + 1) % 2;
        action = vit >= 0 ? 2 : 1;
        if (y >= jump) {
            vit = 0;
            i_ = 0;
            if (++timer == 10) {
                timer = 0;
                vit = -12;
            }
        }
        if (vit < 10) vit += i_;
        moveX = spd;
        moveY = vit;
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 1;
    }

    void touch(Entity& obj) override
    {
        if (!overlaps(obj, 10, 10, 10, 10)) return;
        if (obj.currentMode > 0 && obj.type == 1) hurtMario(obj);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 1;
    }

private:
    int i_ = -1;
};

// tyle349: Side is the resting height. action 1 rises (vit -2) to Side and
// waits for Mario within 60px; action 2 drops at 10 until a floor zeroes vit,
// then waits 20 frames.
class Thwimp final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle349");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 6;
            lr = -1;
        }
        x += 5;
        w = 30;
        h = 40;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        vit = 0;
        slope = 0;
        side_ = y;
        type = 5;
        jump = 5;
        action = 1;
        timer = 0;
        frame = action + 1;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType == 5) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            currentMode = 0;
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action = 3;
            step();
            becomeDead();
        } else if (dieType == 4) {
            explode(x + 10 + moveX - 30, y + 10 + moveY - 17);
            vanish();
        }
        return false;
    }

    void hitFloor() override { game().sound("Bullet_bill"); }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera()) {
            respawnLater(349);
            return;
        }
        mode = g.level()->defaultMode + 1;
        spd = 0;
        if (action == 1) {
            if (y + vit <= side_) vit = side_ - y;
            if (vit == 0) {
                const Entity* m = g.cam.obj;
                const double d = (m ? m->x : kUndef) + 7 - (x + 15);
                if (d * d < 3600) {
                    action = 2;
                    vit = 10;
                }
            }
        } else if (vit == 0) {
            if (++timer == 20) {
                timer = 0;
                action = 1;
                vit = -2;
            }
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    // Three probes on each side (top, +20, bottom).
    void checkCol(Layer* L) override { probeBoxTall(L); }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 1;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 15, 20, 15, 20, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) hurtMario(obj);
        else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) obj.die(4);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 1;
        if (currentMode != mode) currentMode = mode;
    }

private:
    double side_ = 0; // Side
};

// tyle343 / tyle344. Stomped: action 3 (343) or 12 (344), a pile at 6 / 15
// from Timer 5, getting up at 141, walking again after 145. Immune while
// collapsed. 344 also turns to face Mario after 40 frames and every 50
// frames stops to shake (the action table).
class DryBones final : public Actor {
public:
    DryBones(Game& g, bool shaker) : Actor{g}, shaker_{shaker} {}

    void init() override
    {
        Game& g = game();
        setClip(shaker_ ? "tyle344" : "tyle343");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = -2;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        lr = asInt((spd = dir) / 2);
        slope = 0;
        type = 5;
        jump = 5;
        action = 0;
        timer = 0;
        anim_ = 0;
        frame = action + 3 + lr;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType == 5) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action = shaker_ ? 18 : 9;
            step();
            becomeDead();
        } else if (dieType == 2) {
            spawnCoin(g, x + 10 + moveX - 7, y + 10 + moveY - 10);
            vanish();
        } else {
            explode(x + 10 + moveX - 30, y + 10 + moveY - 17);
            vanish();
        }
        currentMode = 0;
        return false;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera()) {
            respawnLater(shaker_ ? 344 : 343);
            return;
        }
        mode = g.level()->defaultMode + 1;
        const int pile = shaker_ ? 15 : 6;
        const int rise = shaker_ ? 12 : 3;
        if (action == 0) {
            if (spd != dir) {
                spd = dir *= -1;
                lr *= -1;
            }
            if (shaker_) {
                const Entity* m = g.cam.obj;
                const double d = (m ? m->x : kUndef) + 7 - (x + 10);
                if ((d < 0 && dir > 0) || (d > 0 && dir < 0)) {
                    if (++timer == 40) {
                        spd = dir *= -1;
                        lr *= -1;
                        timer = 0;
                    }
                } else {
                    timer = 0;
                }
                if (++anim_ == 50) {
                    timer = 30;
                    action = 3;
                    spd = 0;
                    anim_ = 0;
                }
            }
        } else if (shaker_ && action < 12) {
            static constexpr std::array<int, 16> kShake{3, 3, 6, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 6, 3, 0};
            action = kShake[std::min(++anim_ / 4, 15)]; // index 15 (0) always ends it
            if (action == 0) {
                spd = dir;
                anim_ = 0;
            }
        } else if (++timer > 4) {
            action = pile;
            if (timer > 140) {
                action = rise;
                if (timer > 145) {
                    timer = 0;
                    action = 0;
                    spd = dir;
                }
            }
        }
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void checkCol(Layer* L) override { probeBox(L, true); }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 3 + lr;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, shaker_ ? 10 : 5, 10, shaker_ ? 10 : 15, &dx)) return;
        if (shaker_ ? !(action < 12) : action != 0) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (obj.y + obj.h <= y && (!shaker_ || action < 6)) {
                if (obj.vit >= 0) {
                    obj.moveY = y + (shaker_ ? 5 : -10) - (obj.y + obj.h);
                    obj.vit = stompVit();
                    if (shaker_) {
                        anim_ = 0;
                        timer = 0;
                    }
                    spd = 0;
                    action = shaker_ ? 12 : 3;
                    hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - (shaker_ ? 10 : 15));
                    g.sound("collapse");
                }
            } else if (obj.invincible != 2 && obj.slide == 0) {
                obj.die(1);
            } else {
                die(1);
            }
        } else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) {
            obj.die(4);
        } else if (obj.type < 10) {
            if ((dx < 0 && spd > 0) || (dx > 0 && spd < 0)) spd = 0;
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
        if (currentMode != mode) currentMode = mode;
    }

private:
    bool shaker_;
    int anim_ = 0; // Frame (344)
};

class Hopper final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle347");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 6;
            lr = -1;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        vit = 0;
        slope = 0;
        type = 5;
        jump = 5;
        action = 1;
        timer = 0;
        frame = action + 1;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action = 2;
            step();
            becomeDead();
        } else if (dieType == 2) {
            spawnCoin(g, x + 10 + moveX - 7, y + 10 + moveY - 10);
            vanish();
        } else {
            explode(x + 10 + moveX - 30, y + 10 + moveY - 17);
            vanish();
        }
        currentMode = 0;
        return false;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera()) {
            respawnLater(347);
            return;
        }
        mode = g.level()->defaultMode + 1;
        spd = 0;
        if (jump == 0) {
            if (timer == 0) g.sound("top_hit");
            if (++timer == 20) {
                spd = dir *= -1;
                lr *= -1;
                vit = -16;
                timer = 0;
            }
        } else {
            spd = dir;
        }
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 1;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) hurtMario(obj);
        else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) obj.die(4);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 1;
        if (currentMode != mode) currentMode = mode;
    }
};

// Tyle368: rolls at dir (-6), turning at walls. Every Die() explodes it;
// touched by a star Mario it scores twice (once here, once in Die(5)).
class SpikeRoller final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("Tyle368");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            depth = g.getNextLowestDepth(0);
            dir = -6;
            vit = 0;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = dir;
        slope = 0;
        type = 11;
        jump = 5;
        action = 0;
        anim_ = 0;
        frame = 2;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 5) g.addPoint(100, true, false, true, x - 2, y - 10);
        explode(x + 10 + moveX - 30, y + 20 + moveY - 17);
        g.removeProcess(*this);
        depth = g.nextHighestDepth();
        g.removeClip(*this);
        currentMode = 0;
        return false;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera()) {
            depth = g.nextHighestDepth();
            respawnLater(368);
            return;
        }
        mode = g.level()->defaultMode + 1;
        anim_ = (anim_ + 1) % 2;
        if (spd != dir) spd = dir *= -1;
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void touch(Entity& obj) override
    {
        if (!overlaps(obj, 10, 20, 18, 18)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) {
            if (obj.invincible != 2) {
                obj.die(1);
            } else {
                game().addPoint(100, true, false, true, x - 2, y - 10);
                die(5);
            }
        } else if (obj.type == 4) {
            obj.die(4);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = 2 + anim_;
        if (currentMode != mode) currentMode = mode;
    }

private:
    int anim_ = 0; // Frame
};

} // namespace

std::unique_ptr<Actor> makeCastle(Game& game, int graph)
{
    switch (graph) {
    case 346: return std::make_unique<LavaBubble>(game);
    case 349: return std::make_unique<Thwimp>(game);
    case 343: return std::make_unique<DryBones>(game, false);
    case 344: return std::make_unique<DryBones>(game, true);
    case 347: return std::make_unique<Hopper>(game);
    case 368: return std::make_unique<SpikeRoller>(game);
    default: return nullptr;
    }
}

} // namespace smf2
