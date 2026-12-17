// Water enemies:
//   tyle350  Fish: patrols in water (Mode_ai 0 sideways, 1 up and down),
//            flops about on land, where touching it kills it
//   tyle352  Big fish (40x40) patrolling sideways or up and down
//   tyle353  Big spark (40x40) crawling around blocks, 2 px a frame
//   tyle354  Fish that chases Mario while he is within 60x40 px
//   tyle355  30x20 swimmer dashing left; only shells and fireballs hurt it
//   tyle379  Jumping fish: hops along the surface, or leaps out of the water
// 350, 352 and 379 replace their own cell by the water tile next to them unless
// the whole level is under water (default_mode 25).
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>

namespace smf2 {

namespace {

constexpr double T = kTileSize;

// The spawn cell takes the water graphic of its left (else right) neighbour.
void fillWater(Game& g, int px, int py)
{
    Layer& L = *g.level();
    if (L.defaultMode == 25) return;
    for (int side : {-1, 1}) {
        if (L.mapAt(py, px + side) == kColWater) {
            L.setGraph(py, px, L.graphAt(py, px + side));
            L.setMap(py, px, 35);
            g.attachTile(L, py, px);
            return;
        }
    }
}

// Get_out_of_water() of the swimmers: landing on the surface row keeps them
// in water (Mode += 25) instead of letting them fall out.
void stayInWater(Entity& self, int px)
{
    if (self.jump == 0) return;
    const Layer* L = self.layerId;
    if (!L) return;
    const int row = asInt((self.y + self.moveY - L->posY - L->vit) / T);
    const double surface = row * T + 20 + L->posY + L->vit;
    if (L->mapAt(row, px) == kColWater) {
        self.mode += 25;
    } else if (self.y >= surface - L->vit) {
        self.vit = 0;
        self.moveY = surface - self.y;
        self.mode += 25;
    }
}

class WaterFish final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle350");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = -2;
            lr = -1;
            fillWater(g, spawnX, spawnY);
        }
        modeAi = spawnX % 2 != 0 ? 1 : 0;
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 26;
        mode = 26;
        spd = dir;
        vit = 0;
        slope = 0;
        type = 5;
        jump = 5;
        action = 0;
        timer = 0;
        frame = action + 3 + lr;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 318;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action += 3;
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

    void getOutOfWater(int px, int /*py*/) override { stayInWater(*this, px); }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera()) {
            respawnLater(350);
            return;
        }
        mode = g.level()->defaultMode + 1;
        if (currentMode == 26) {
            action = 0;
            if (modeAi == 0) {
                vit = 0;
                if (spd != dir || ++timer == 50) {
                    timer = 0;
                    spd = dir *= -1;
                    lr *= -1;
                }
            } else {
                spd = 0;
                if (vit != dir || ++timer == 40) {
                    timer = 0;
                    vit = dir *= -1;
                }
            }
        } else {
            timer = -1;
            action = 6;
            if (jump == 0) {
                static constexpr std::array<int, 3> kHop{-10, -12, -10};
                vit = kHop[g.random(3)];
                if (g.random(10) < 5 || spd != dir) {
                    spd = dir *= -1;
                    lr *= -1;
                }
            }
            if (vit < 10) vit += 2;
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 3 + lr;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) {
            if (currentMode > 25) hurtMario(obj);
            else die(1);
        } else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) {
            obj.die(1);
            game().addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
        if (currentMode != mode) currentMode = mode;
    }
};

class BigSwimmer final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle352");
        g.pushProcess(*this);
        claimSpawn();
        dir = -2;
        fillWater(g, spawnX, spawnY);
        modeAi = spawnX % 2 != 0 ? 1 : 0;
        w = 40;
        h = 40;
        colRight = 39;
        colMid = 19;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = dir;
        vit = 0;
        lr = -1;
        slope = 0;
        type = 5;
        jump = 5;
        i_ = 0;
        anim_ = 0;
        frame = anim_ + 2;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            step();
            becomeDead();
        } else if (dieType == 2) {
            spawnCoin(g, x + 20 + moveX - 7, y + 20 + moveY - 10);
            vanish();
        } else {
            explode(x + 20 + moveX - 30, y + 20 + moveY - 17);
            vanish();
        }
        currentMode = 0;
        return false;
    }

    void getOutOfWater(int px, int /*py*/) override { stayInWater(*this, px); }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera(20, 20)) {
            respawnLater(352);
            return;
        }
        mode = g.level()->defaultMode + 1;
        i_ = (i_ + 1) % 8;
        anim_ = i_ / 4;
        if (modeAi == 0) {
            vit = 0;
            if (spd != dir) spd = dir *= -1;
        } else {
            spd = 0;
            if (vit != dir) vit = dir *= -1;
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = anim_ + 2;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 20, 20, 16, 16, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) hurtMario(obj);
        else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) obj.die(4);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = anim_ + 2;
        if (currentMode != mode) currentMode = mode;
    }

private:
    int i_ = 0;
    int anim_ = 0; // Frame
};

// tyle353: the 40x40 counterpart of tyle348 at speed 2. Current_mode stays 51.
class BigSpark final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle353");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 0;
            vit = 0;
            lr = 0;
        }
        w = 40;
        h = 40;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 51;
        mode = 0;
        spd = -2;
        slope = 0;
        type = 5;
        jump = 5;
        action = 2;
        i_ = 0;
        anim_ = 0;
        frame = anim_ + 2;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = spd > 0 ? 2 : -2;
            vit = -10;
            action = 10;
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
        if (!nearCamera()) {
            respawnLater(353);
            return;
        }
        lr = 0;
        i_ = (i_ + 1) % 8;
        anim_ = i_ / 4;
        if (action == 2) {
            if (spd == 0) {
                action = 5;
                vit = -2;
            } else {
                if (vit == 2) {
                    spd = 0;
                    vit = 2;
                    action = 3;
                    lr = 4;
                }
                vit = 2;
            }
        } else if (action == 3) {
            if (vit == 0) {
                action = 2;
                spd = -2;
            } else {
                if (spd == 2) {
                    spd = 2;
                    vit = 0;
                    action = 4;
                    lr = 4;
                }
                spd = 2;
            }
        } else if (action == 4) {
            if (spd == 0) {
                action = 3;
                vit = 2;
                spd = 0;
            } else {
                if (vit == -2) {
                    spd = 0;
                    vit = -2;
                    action = 5;
                    lr = 4;
                }
                vit = -2;
            }
        } else if (action == 5) {
            if (vit == 0) {
                action = 4;
                spd = 2;
            } else {
                if (spd == -2) {
                    spd = -2;
                    vit = 0;
                    action = 2;
                    lr = 4;
                }
                spd = -2;
            }
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    // Three probes per side (0, 20, 39), at the new y while moving vertically.
    void checkCol(Layer* L) override
    {
        layerId = L;
        if (!L) return;
        using H = TileHandlers;
        double ly = (action == 3 || action == 5) ? y - L->posY + moveY : y - L->posY;
        double lx = x - L->posX - L->spd;
        for (double oy : {0.0, 20.0, h - 1}) tileCall(L, asInt((ly + oy) / T), asInt((lx + moveX) / T), &H::right);
        for (double oy : {0.0, 20.0, h - 1}) tileCall(L, asInt((ly + oy) / T), asInt((lx + moveX + 39) / T), &H::left);
        ly = y - L->posY - L->vit;
        lx = x + moveX - L->posX - L->spd;
        tileCall(L, asInt((ly + moveY) / T), asInt((lx + 20) / T), &H::upM);
        tileCall(L, asInt((ly + moveY) / T), asInt((lx + 39) / T), &H::up);
        tileCall(L, asInt((ly + moveY) / T), asInt(lx / T), &H::up);
        ly = y + (h - 1) - L->posY - L->vit;
        lx = x + moveX - L->posX - L->spd;
        tileCall(L, asInt((ly + moveY) / T), asInt((lx + 20) / T), &H::downM);
        tileCall(L, asInt((ly + moveY) / T), asInt(lx / T), &H::down);
        tileCall(L, asInt((ly + moveY) / T), asInt((lx + 39) / T), &H::down);
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = anim_ + 2;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 20, 20, 16, 16, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) hurtMario(obj);
        else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) obj.die(4);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = anim_ + 2;
    }

private:
    int i_ = 0;
    int anim_ = 0; // Frame
};

// tyle354: action 0 sinks slowly (vit up to 2) until Mario comes near, then
// chases him (action 3), turning after 15 frames facing away; 100 frames
// out of range and it gives up.
class Chaser final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle354");
        g.pushProcess(*this);
        if (!generated) claimSpawn();
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        spd = 0;
        dir = 2;
        lr = 1;
        slope = 0;
        type = 11;
        jump = 5;
        action = 0;
        timer = 0;
        i_ = 0;
        modeAi = 0;
        frame = action + 3 + lr;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 318;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action = 6;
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
            respawnLater(354);
            return;
        }
        const Entity* m = g.cam.obj;
        const double mx = m ? m->x : kUndef;
        const double my = m ? m->y + m->h / 2 : kUndef;
        const double dx = mx + 7 - (x + 10);
        double dy = my - (y + 10);
        const bool near = dx * dx < 3600 && dy * dy < 1600;
        if (action == 0) {
            if (near) {
                action = 3;
                dir = dx >= 0 ? 2 : -2;
                lr = asInt(dir / 2);
            }
            if (vit < 2) ++vit;
        } else {
            i_ = (i_ + 1) % 2;
            if (dir != (dx >= 0 ? 2 : -2)) {
                if (++timer == 15) {
                    timer = 0;
                    dir *= -1;
                    lr *= -1;
                }
            } else {
                timer = 0;
            }
            const double targetX = dir;
            dy = y + 10 - my;
            const double targetY = dy * dy > 400 ? (dy < 0 ? 2 : -2) : 0;
            if (vit < targetY) vit += i_;
            else if (vit > targetY) vit += -i_;
            if (spd < targetX) spd += i_;
            else if (spd > targetX) spd += -i_;
            if (!near && ++modeAi == 100) {
                modeAi = 0;
                timer = 0;
                action = 0;
                spd = 0;
                lr = 1;
            }
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = 3 + action + lr;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) {
            hurtMario(obj);
        } else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) {
            obj.die(1);
            game().addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
    }

private:
    int i_ = 0;
};

// tyle355: 30x20 swimmer dashing left (-2, bursts of -5). _type 11, no tile
// collision. Only shells (Die(1)) and fireballs (obj.Die(4) on itself, then
// Die(4) when the fireball calls back) affect it.
class Dasher final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle355");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = -2;
            modeAi = 0;
        }
        w = 30;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        spd = dir;
        lr = asInt(spd / 2);
        slope = 0;
        type = 11;
        jump = 5;
        action = 0;
        timer = 0;
        frame = action + 3 + lr;
    }

    bool die(int dieType) override
    {
        if (dieType == 1) {
            game().addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action = 3;
            step();
            becomeDead();
        } else if (dieType == 4) {
            explode(x + 15 + moveX - 30, y + 10 + moveY - 17);
            vanish();
        }
        currentMode = 0;
        return false;
    }

protected:
    void act() override
    {
        if (!nearCamera(15, 10)) {
            respawnLater(355);
            return;
        }
        action = 0;
        int target = -2;
        if (++timer >= 15) {
            action = 3;
            target = -5;
            if (timer == 25) timer = 0;
        }
        if (spd < target) ++spd;
        else if (spd > target) --spd;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        frame = 3 + action + lr;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, w / 2, 10, w / 2, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) hurtMario(obj);
        else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) obj.die(4);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
    }
};

// tyle379: jumping fish. No Level_col (so Get_out_of_water never runs).
// Mode_ai 0 (odd columns) swims along the surface row at jump and leaps every
// third turn; Mode_ai 1 jumps out of the water (tyle378 throws these upward).
class JumpingFish final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle379");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = -4;
            lr = -1;
            modeAi = spawnX % 2 != 0 ? 0 : 1;
            vit = -16 * modeAi;
            fillWater(g, spawnX, spawnY);
        }
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 1;
        spd = dir;
        slope = 0;
        side_ = 0;
        type = 5;
        jump = asInt(y);
        action = 0;
        timer = 15;
        frame = action + 3 + lr;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 318;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action += 3;
            step();
            becomeDead();
        } else if (dieType == 2) {
            spawnCoin(g, x + 10 + moveX - 7, y + 10 + moveY - 10);
            vanish();
        } else {
            g.effect("Explode", x + 10 + moveX - 30, y + 10 + moveY - 17); // no sound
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
            respawnLater(379);
            return;
        }
        mode = g.level()->defaultMode + 1;
        if (modeAi == 0) {
            spd = 0;
            if (y == jump) {
                if (++timer == 25) {
                    dir *= -1;
                    lr *= -1;
                    timer = 0;
                }
                if (timer == 12 && ++side_ == 3) {
                    side_ = 0;
                    vit = -16;
                }
                spd = dir;
            }
            if (vit < 10) vit += 1;
            if (y + vit >= jump) vit = jump - y;
        } else {
            spd = dir;
            if (vit < 10) vit += 1;
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 3 + lr;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) {
            hurtMario(obj);
        } else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) {
            obj.die(1);
            game().addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
        currentMode = mode;
    }

private:
    int side_ = 0;
};

} // namespace

std::unique_ptr<Actor> makeWater(Game& game, int graph)
{
    switch (graph) {
    case 350: return std::make_unique<WaterFish>(game);
    case 352: return std::make_unique<BigSwimmer>(game);
    case 353: return std::make_unique<BigSpark>(game);
    case 354: return std::make_unique<Chaser>(game);
    case 355: return std::make_unique<Dasher>(game);
    case 379: return std::make_unique<JumpingFish>(game);
    default: return nullptr;
    }
}

} // namespace smf2
