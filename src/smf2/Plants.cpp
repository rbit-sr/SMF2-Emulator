// Plants:
//   tyle324  Piranha plant in a pipe: rises when Mario is not right next to it
//   tyle325  the same, spitting two Plant_firebal at the top
//   tyle330  upside-down Piranha plant (40px tall) going down and up
//   tyle332  Volcano plant: shoots four Volcano_plant_fire every 120 frames
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>

namespace smf2 {

namespace {

// Plant_firebal: hops out of a fire Piranha plant; hurts Mario only.
class PlantFireball final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("Plant_firebal");
        g.pushProcess(*this);
        w = 10;
        h = 10;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = -10;
        spd = dir;
        type = 10;
        jump = kJumpUndefined;
        frame = 2;
    }

protected:
    void act() override
    {
        const Camera& cam = game().cam;
        const double dx = x + 5 - (-cam.camX + 160);
        const double dy = y + 5 - (-cam.camY + 120);
        if (dx * dx < 28900 && dy * dy < 16900) {
            if (jump == 0) vit = -10; // never: nothing sets its jump
            if (vit < 8) vit += 2;
            else if (spd > 1) --spd;
            else if (spd < -1) ++spd;
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
        } else {
            vanish();
        }
    }

    void collide() override {}

    void touch(Entity& obj) override
    {
        if (overlaps(obj, 5, 5, 5, 5) && obj.currentMode > 0 && obj.type == 1) obj.die(1);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = 2;
    }

private:
    static constexpr int kJumpUndefined = -0x7fff; // jump is undefined (!= 0)
};

// Volcano_plant_fire: flies out to x + jump (jump = +-30/+-60 set by the
// plant), then drifts down wobbling left and right.
class VolcanoFire final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("Volcano_plant_fire");
        g.pushProcess(*this);
        w = 10;
        h = 10;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        spd = 0;
        dir = 1;
        type = 10;
        action = 0;
        counter_ = 0;
        targetX_ = x + 5 + jump; // Timer
        frame = action + 2;
    }

protected:
    void act() override
    {
        if (nearCamera(5, 5)) {
            if (x + 5 != targetX_ && action == 0) {
                spd = jump / 15.0;
            } else {
                if (action == 0) {
                    action = 1;
                    spd = 0;
                }
                if (spd == 0) {
                    spd = dir;
                } else if (spd == dir) {
                    spd = 0;
                    dir *= -1;
                }
            }
            if (vit < 2) vit += 1;
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
        } else {
            vanish();
        }
    }

    void collide() override {}

    void touch(Entity& obj) override
    {
        if (overlaps(obj, 5, 5, 5, 5) && obj.currentMode > 0 && obj.type == 1) obj.die(1);
    }

    void step() override
    {
        counter_ = (counter_ + 1) % 4;
        x += moveX;
        y += moveY;
        frame = counter_ / 2 + 2;
    }

private:
    int counter_ = 0;
    double targetX_ = 0;
};

// tyle324 / tyle325 / tyle330. jump holds the resting (hidden) y.
class Piranha final : public Actor {
public:
    Piranha(Game& g, int graph) : Actor{g}, graph_{graph} {}

    void init() override
    {
        Game& g = game();
        setClip(graph_ == 324 ? "tyle324" : graph_ == 325 ? "tyle325" : "tyle330");
        g.pushProcess(*this);
        rememberSpawnTile();
        g.level()->setGraph(spawnY, spawnX, 0);
        swapToLowest();
        w = 20;
        h = graph_ == 330 ? 40 : 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        vit = 0;
        lr = 0;
        x += 10;
        jump = asInt(graph_ == 330 ? y - 40 : y + 20);
        slope = 0;
        type = 10;
        action = 0;
        timer = 0;
        frame = 2;
    }

    bool eated(Entity& eater) override
    {
        if (y == jump) return false;
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 324;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        const double cy = graph_ == 330 ? 20 : 10;
        if (graph_ == 330) {
            if (dieType == 1 || dieType > 5) g.addPoint(100, true, true, true, x - 2, y - 10);
            if (dieType == 1 || dieType > 5 || dieType == 2) {
                g.effect("Explode2", x + 10 + moveX - 10, y + cy + moveY - 10);
            } else {
                g.effect("Explode", x + 10 + moveX - 30, y + cy + moveY - 17);
            }
            g.swapToTop(*this);
            vanish();
        } else if (dieType == 1) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            step();
            becomeDead();
            g.swapToTop(*this);
        } else if (dieType == 2) {
            spawnCoin(g, x + 10 + moveX - 7, y + 10 + moveY - 10);
            g.swapToTop(*this);
            vanish();
        } else {
            g.effect("Explode", x + 10 + moveX - 30, y + 10 + moveY - 17);
            g.swapToTop(*this);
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
            g.level()->setGraph(spawnY, spawnX, graph_);
            g.swapToTop(*this);
            vanish();
            return;
        }
        const Entity* m = g.cam.obj;
        const double dx = (m ? m->x : kUndef) + 7 - (x + 10);
        mode = g.level()->defaultMode + 1;
        if (graph_ == 330) {
            if (y == jump) {
                vit = 0;
                if (++timer == 40) {
                    vit = 2;
                    timer = 0;
                }
            } else if (y == jump + 40) {
                if (++timer < 40) {
                    vit = 0;
                } else {
                    vit = -2;
                    timer = 0;
                }
            }
        } else if (y >= jump) {
            vit = 0;
            if (dx * dx > 1600 && ++timer == 30) { // not while Mario stands next to the pipe
                vit = -12;
                timer = 0;
            }
        } else if (graph_ == 325) {
            action = 0;
            if (vit > -7 && vit < 1) {
                if (vit == -2) spit();
                action = 1;
            }
            if (vit < 1) vit += 1;
        } else if (vit < 1) {
            vit += 1;
        }
        moveX = spd;
        moveY = vit;
    }

    void collide() override {}

    void deadAct() override
    {
        if (!fallDead()) frame = 2;
    }

    void touch(Entity& obj) override
    {
        if (y == jump) return; // hidden in the pipe
        double dx = 0;
        const double half = graph_ == 330 ? 20 : 10;
        if (!overlaps(obj, 10, half, 10, half, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (graph_ != 330 && obj.y + obj.h <= y) {
                if (obj.vit >= 0) {
                    if (g.state.marioSuit < 5) {
                        if (obj.invincible != 2) obj.die(1);
                        else die(1);
                    } else { // Yoshi's feet are safe
                        obj.moveY = y + moveY - (obj.y + obj.h);
                        obj.vit = stompVit();
                        hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                        g.sound("hit_type2");
                    }
                }
            } else if (obj.invincible != 2) {
                obj.die(1);
            } else {
                die(1);
            }
        } else if (obj.type < 4 && (obj.dir != 0 || obj.carrier)) {
            lr = dx <= 0 ? -1 : 1;
            if (obj.carrier || obj.type == 3) {
                obj.lr = -lr;
                obj.die(1);
            }
            hitStar(x + moveX + w / 2 - 10, obj.y + obj.moveY + obj.h / 2 - 10);
            die(1);
        } else if (obj.type == 4) {
            obj.die(1);
            g.addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = 2 + action;
    }

private:
    void swapToLowest()
    {
        Game& g = game();
        g.swapToTop(*this); // leaves the tile slot
        depth = g.getNextLowestDepth(0);
    }

    void spit()
    {
        Game& g = game();
        for (int side : {-1, 1}) {
            auto f = std::make_unique<PlantFireball>(g);
            f->y = y - 5;
            f->x = x + (side < 0 ? 5 : 10);
            f->dir = side * 5;
            g.spawn(std::move(f));
        }
    }

    int graph_;
};

// tyle332: walks nowhere, flashes for 60 frames, fires, rests.
class VolcanoPlant final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle332");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 0;
            vit = 0;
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
        slope = 0;
        type = 5;
        jump = 5;
        action = 0;
        counter_ = 0;
        timer = 0;
        frame = action + 2;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 318;
        frame = 2;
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
            respawnLater(332);
            return;
        }
        if (++timer < 60) {
            counter_ = (counter_ + 1) % 8;
            action = counter_ / 4;
        } else if (timer < 120) {
            if (timer == 61) {
                static constexpr std::array<std::array<int, 2>, 4> kShots = {{{-12, -30}, {-12, 30}, {-10, 60}, {-10, -60}}};
                for (const auto& s : kShots) {
                    auto f = std::make_unique<VolcanoFire>(g);
                    f->y = y - 10;
                    f->x = x + 10 - 5;
                    f->vit = s[0];
                    f->jump = s[1];
                    g.spawn(std::move(f));
                }
            }
            action = 2;
        } else {
            timer = 0;
            action = 0;
            counter_ = 0;
        }
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void deadAct() override
    {
        if (!fallDead()) frame = 2;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (obj.y + obj.h <= y) {
                if (obj.vit >= 0) {
                    if (g.state.marioSuit < 5) {
                        if (obj.invincible != 2) obj.die(1);
                        else die(1);
                    } else {
                        obj.moveY = y + 5 - (obj.y + obj.h);
                        obj.vit = stompVit();
                        g.addPoint(100, true, false, true, x - 2, y - 10);
                        die(4);
                    }
                }
            } else if (obj.invincible != 2) {
                obj.die(1);
            } else {
                die(1);
            }
        } else if (obj.type < 4 && (obj.dir != 0 || obj.carrier)) {
            lr = dx <= 0 ? -1 : 1;
            if (obj.carrier || obj.type == 3) {
                obj.lr = -lr;
                obj.die(1);
            }
            hitStar(x + moveX + w / 2 - 10, obj.y + obj.moveY + obj.h / 2 - 10);
            die(1);
        } else if (obj.type == 4) {
            obj.die(1);
            g.addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 2;
    }

private:
    int counter_ = 0; // Frame
};

} // namespace

std::unique_ptr<Actor> makePlant(Game& game, int graph)
{
    switch (graph) {
    case 324:
    case 325:
    case 330: return std::make_unique<Piranha>(game, graph);
    case 332: return std::make_unique<VolcanoPlant>(game);
    default: return nullptr;
    }
}

} // namespace smf2
