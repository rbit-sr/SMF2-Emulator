// Lakitu and the level-wide generators:
//   Tyle336  Spiny: walks, turns at walls; thrown as an egg (action 3) that
//            hatches walking towards Mario on landing
//   tyle363  Lakitu. Mode_ai 0 rides a tyle364 cloud, chasing Mario and
//            throwing spinies; Mode_ai 1 (placed as a tile) pops out of a pipe
//   tyle364  Lakitu's cloud: four Chain_link puffs around it; attaches its Lakitu
//   tyle377  Cannon firing a bullet (tyle338) at Mario every 60 frames
//   tyle378  Generator (column mod 3): bullets from the screen sides, tyle337
//            from the sides, or jumping fish (tyle379) from below
//   tyle380  Auto-scroll (column mod 3): camera scrolls up, or right, or the
//            second layer bobs up and down
//   tyle384  Auto-scroll (column mod 3): scrolls right bobbing up and down, or
//            right with a climb or drop now and then, or layer 2 rises to y 0
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>
#include <cmath>

namespace smf2 {

namespace {

double camObjX(const Game& g)
{
    const Entity* m = g.cam.obj;
    return m ? m->x : kUndef;
}

class Spiny final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("Tyle336");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = -2;
            action = 0;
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
        spd = dir;
        slope = 0;
        type = 5;
        jump = 5;
        frame = action + 3 + lr;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 336;
        frame = action + 3 + lr;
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
            action = 3;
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
            respawnLater(336);
            return;
        }
        mode = g.level()->defaultMode + 1;
        if (action == 0) {
            if (spd != dir) { // stopped by a wall
                dir *= -1;
                spd = dir;
                lr *= -1;
            }
        } else if (jump == 0) { // the egg landed
            dir = camObjX(g) + 7 >= x + 10 ? 2 : -2;
            spd = dir;
            lr = asInt(spd / 2);
            action = 0;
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
        frame = 6 + lr;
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
                        if (obj.invincible != 2 && obj.slide == 0) obj.die(1);
                        else die(1);
                    } else { // on Yoshi
                        obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                        obj.vit = stompVit();
                        g.addPoint(100, true, false, true, x - 2, y - 10);
                        die(4);
                    }
                }
            } else if (obj.invincible != 2 && obj.slide == 0) {
                obj.die(1);
            } else {
                die(1);
            }
        } else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) {
            obj.die(1);
            g.addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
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
};

// tyle363: no Level_col; update() never sets Current_mode.
class Lakitu final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle363");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            depth = g.getNextLowestDepth(0); // behind the pipe
            modeAi = 1;
            y += 20;
            x += 10;
        }
        lr = -1;
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        dir = 0;
        vit = 0;
        slope = 0;
        side_ = 2;
        type = 5;
        jump = asInt(y);
        action = 0;
        i_ = 0;
        timer = 0;
        frame_ = 0;
        frame = action + 3 + lr;
    }

    bool eated(Entity& eater) override
    {
        if (!(modeAi == 1 && y < jump)) return false;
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
        if (Entity* c = carrier.get()) c->die(2);
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            if (dieType != 6) {
                spd = lr > 0 ? 2 : -2;
                vit = -10;
            } else {
                spd = 0;
                vit = 0;
            }
            action = 0;
            step();
            becomeDead();
        } else {
            if (modeAi == 1) depth = g.nextHighestDepth();
            if (dieType == 2) {
                spawnCoin(g, x + 10 + moveX - 7, y + 10 + moveY - 10);
            } else {
                explode(x + 10 + moveX - 30, y + 10 + moveY - 17);
            }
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
            if (!generated) {
                g.level()->setGraph(spawnY, spawnX, 363);
                depth = g.nextHighestDepth();
            } else {
                g.level()->setGraph(spawnY, spawnX, 364);
                if (Entity* c = carrier.get()) c->die(1);
            }
            vanish();
            return;
        }
        mode = g.level()->defaultMode + 1;
        i_ = (i_ + 1) % 2;
        dir = camObjX(g) + 7 >= x + 10 ? 5 : -5;
        if (modeAi == 0) {
            action = 0;
            if (spd < dir) spd += i_;
            else if (spd > dir) spd += -i_;
            if (++timer == 20) {
                timer = 0;
                side_ *= -1;
            }
            if (vit < side_) vit += i_;
            else if (vit > side_) vit += -i_;
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            if (Entity* c = carrier.get()) {
                c->moveX = moveX;
                c->moveY = moveY;
            }
            if (++frame_ > 50) {
                action = 3;
                if (frame_ == 55) throwSpiny();
                if (frame_ == 70) frame_ = 0;
            } else {
                lr = asInt(dir / 5);
            }
        } else {
            if (frame_ == 0) {
                if (++timer == 20) {
                    lr = asInt(dir / 5);
                    frame_ = 1;
                    timer = 0;
                    side_ = 0;
                }
            } else if (frame_ == 1) {
                if (++timer > 20) {
                    if (++side_ == 10) {
                        side_ = 0;
                        lr *= -1;
                    }
                    if (timer == 60) {
                        lr = asInt(dir / 5);
                        frame_ = 2;
                        timer = 0;
                    }
                }
            } else if (++timer > 20) {
                action = 3;
                if (timer == 21) throwSpiny();
                if (timer == 30) {
                    action = 0;
                    timer = -40;
                    frame_ = 0;
                }
            }
            static constexpr std::array<int, 3> kRise{0, -14, -20};
            const double target = jump + kRise[frame_];
            vit = 0;
            if (y < target) vit = 2;
            else if (y > target) vit = -2;
            moveX = spd;
            moveY = vit;
        }
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 3 + lr;
    }

    void touch(Entity& obj) override
    {
        if (!(modeAi == 0 || y < jump)) return;
        double dx = 0;
        if (!overlaps(obj, 10, 19, 10, 19, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) {
            if (obj.y + obj.h <= y) {
                if (obj.vit >= 0) {
                    obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                    obj.vit = stompVit();
                    hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY);
                    die(6);
                }
            } else {
                hurtMario(obj);
            }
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
    void throwSpiny()
    {
        if (Actor* s = attachObject(336, x + 10 + moveX + 10 * lr - 10, y + 10 + moveY - 10)) {
            s->action = 3;
            s->vit = -12;
            s->lr = 0;
            s->dir = 2 * lr;
            s->generated = true;
        }
    }

    int side_ = 2;
    int i_ = 0;
    int frame_ = 0; // Frame
};

class Cloud final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle364");
        g.pushProcess(*this);
        g.swapToTop(*this, 6);
        rememberSpawnTile();
        g.level()->setGraph(spawnY, spawnX, 0);
        w = 30;
        h = 30;
        currentMode = 0;
        spd = 0;
        vit = 0;
        type = 11;
        action = 0;
        j_ = -1;
        for (int k = 0; k < 4; ++k) {
            Prop* p = g.spawn(std::make_unique<Prop>(g, "Chain_link"));
            p->depth = depth - (k < 2 ? 5 - k : 5 - (k + 1));
            p->x = x + kMoveX[k * 4];
            p->y = y + kMoveY[k * 4];
            p->frame = 4;
            puffs_[static_cast<size_t>(k)] = p;
        }
        auto lak = std::make_unique<Lakitu>(g);
        lak->x = x + 8;
        lak->y = y - 18;
        lak->spawnX = spawnX;
        lak->spawnY = spawnY;
        lak->carrier = this;
        lak->modeAi = 0;
        lak->generated = true;
        Lakitu* l = g.spawn(std::move(lak));
        l->depth = depth - 3;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        for (Ref<>& r : puffs_) {
            Entity* p = r.get();
            if (!p) continue;
            const double px = p->x;
            const double py = p->y;
            g.removeClip(*p);
            if (dieType == 2) g.effect("Explode2", px, py);
        }
        vanish();
        return false;
    }

protected:
    void collide() override {}

    void step() override
    {
        x += moveX;
        y += moveY;
        j_ = (j_ + 1) % 24;
        const int f = j_ / 6;
        for (size_t k = 0; k < 4; ++k) {
            if (Entity* p = puffs_[k].get()) {
                p->x = x + kMoveX[k * 4 + static_cast<size_t>(f)];
                p->y = y + kMoveY[k * 4 + static_cast<size_t>(f)];
            }
        }
    }

private:
    static constexpr std::array<int, 16> kMoveY{0, 2, 3, 2, 2, 3, 2, 0, 7, 7, 7, 8, 7, 7, 8, 7};
    static constexpr std::array<int, 16> kMoveX{0, 1, 3, 1, 16, 14, 13, 14, 3, 4, 5, 4, 13, 12, 10, 12};
    std::array<Ref<>, 4> puffs_;
    int j_ = -1;
};

class Cannon final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle377");
        g.pushProcess(*this);
        claimSpawn();
        w = kUndef; // 20 + Mode_ai * 20 with Mode_ai undefined
        h = 20;
        currentMode = 0;
        layer = g.level();
        mode = 0;
        lr = 0;
        dir = 0;
        slope = 0;
        type = 11;
        jump = 5;
        action = 0;
        timer = 30;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera()) {
            respawnLater(377);
            return;
        }
        if (++timer == 60) {
            const double ls = layer ? layer->spd : 0;
            const double lv = layer ? layer->vit : 0;
            dir = camObjX(g) + 7 >= x + 10 ? 4 : -4;
            g.sound("Bullet_bill");
            if (Actor* b = attachObject(338, x + ls, y + lv)) {
                b->modeAi = 0;
                b->lr = 0;
                b->dir = dir;
                b->generated = true;
            }
            g.effect("Explode2", x + dir + ls, y + lv);
            timer = 0;
        }
    }

    void collide() override {}
};

class Generator final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle378");
        g.pushProcess(*this);
        claimSpawn();
        currentMode = 0;
        type = 19;
        mode = 0;
        lr = 0;
        dir = 0;
        timer = 0;
        modeAi = asInt(x / kTileSize) % 3; // x is a tile position
    }

    bool die(int) override
    {
        vanish();
        return false;
    }

protected:
    void act() override
    {
        Game& g = game();
        const double left = -g.level()->clipX;
        const double top = -g.level()->clipY;
        if (modeAi == 0) {
            if (++timer == 30) {
                g.sound("Bullet_bill");
                const int s = g.random(10) <= 5 ? -1 : 1;
                Actor* b = attachObject(338, 0, 0);
                const double by = top + kTileSize + g.random(10) * kTileSize;
                if (b) {
                    b->y = by;
                    b->x = left + kStageCentreX + 170 * -s - 10;
                    b->modeAi = 0;
                    b->dir = 5 * s;
                    b->generated = true;
                }
                timer = 0;
            }
        } else if (modeAi == 1) {
            if (++timer == 30) {
                const int s = g.random(10) <= 5 ? -1 : 1;
                Actor* o = attachObject(337, 0, 0);
                const double oy = top + g.random(10) * kTileSize;
                if (o) {
                    o->y = oy;
                    o->x = left + kStageCentreX + 170 * -s - 10;
                    o->modeAi = 0;
                    o->generated = true;
                }
                timer = 0;
            }
        } else if (++timer == 30) {
            Actor* f = attachObject(379, 0, 0);
            const int s = g.random(10) <= 5 ? -1 : 1;
            const double fx = left + kStageCentreX + (120 - g.random(3) * kTileSize) * -s;
            if (f) {
                f->y = top + kStageHeight;
                f->x = fx;
                f->modeAi = 1;
                f->dir = 4 * s;
                f->lr = s;
                f->vit = -18;
                f->generated = true;
            }
            timer = g.random(10);
        }
    }

    void collide() override {}

    // No overlap test: any other _type 19 clip (another generator) kills both.
    void touch(Entity& obj) override
    {
        if (obj.type == 19) {
            obj.die(1);
            die(1);
        }
    }
};

// tyle380: runs first every frame (Process.unshift) and moves _root.level2.
class AutoScroll final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle380");
        // A second scroller removes itself, but the original still unshifts
        // the dead clip and still switches the camera. Only the camera part
        // is kept here (no level has two).
        const bool duplicate = g.autoScroll.get() != nullptr;
        if (!duplicate) g.unshiftProcess(*this);
        rememberSpawnTile();
        g.level()->setGraph(spawnY, spawnX, 0);
        modeAi = asInt(x / kTileSize) % 3;
        if (modeAi == 0) g.cam.type = 3;
        else if (modeAi == 1) g.cam.type = 2;
        scrollY_ = 0;
        timer = 0;
        dir = 1;
        if (duplicate) {
            g.removeClip(*this);
            return;
        }
        g.autoScroll = this;
    }

protected:
    void act() override
    {
        Game& g = game();
        Camera& c = g.cam;
        Layer* l2 = g.level2();
        if (modeAi == 0) {
            double d = 1;
            const double lim = c.camH - 120;
            const double dis = c.camY + lim + d;
            if (dis * dis > lim * lim) d -= dis >= 0 ? dis - lim : dis + lim;
            c.autoSpd = 0;
            c.autoVit = d;
            if (l2) {
                l2->spd = 0;
                l2->vit = -d;
            }
        } else if (modeAi == 1) {
            double d = -1;
            const double lim = c.camW - 160;
            const double dis = c.camX + lim + d;
            if (dis * dis > lim * lim) d -= dis >= 0 ? dis - lim : dis + lim;
            c.autoSpd = d;
            c.autoVit = 0;
            if (l2) {
                l2->spd = -d;
                l2->vit = 0;
            }
        } else {
            if (++timer == 140) {
                dir *= -1;
                timer = 0;
            }
            if (scrollY_ < dir) ++scrollY_;
            else if (scrollY_ > dir) --scrollY_;
            if (l2) {
                l2->spd = 0;
                l2->vit = scrollY_;
            }
        }
    }

    void collide() override {}

    void step() override
    {
        if (Layer* l2 = game().level2()) {
            l2->prevSpd = l2->spd;
            l2->posX += l2->spd;
            l2->prevVit = l2->vit;
            l2->posY += l2->vit;
        }
    }

private:
    int scrollY_ = 0;
};

// tyle384: the second auto-scroll, by column mod 3 (the editor's A4-A6). Like
// tyle380 it runs first every frame and moves _root.level2; it shares its
// _name, so whichever of the two comes second removes itself.
//   0: the screen scrolls right (camera Type_5) while bobbing up and down
//      along a circle of radius 20 (2 degrees a frame).
//   1: the screen scrolls right; from Timer 60 to 140 it also moves 1 px a
//      frame up or down, the other way each time (Timer starts at -100).
//   2: the camera is left alone; layer 2 moves up 1 px a frame until it is
//      back at y 0.
class AutoScroll2 final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle384");
        const bool duplicate = g.autoScroll.get() != nullptr;
        if (!duplicate) g.unshiftProcess(*this);
        rememberSpawnTile();
        g.level()->setGraph(spawnY, spawnX, 0);
        modeAi = asInt(x / kTileSize) % 3;
        if (modeAi == 0) {
            g.cam.type = 5;
            timer = 40; // unused
        } else if (modeAi == 1) {
            timer = -100;
            g.cam.type = 5;
        }
        angle_ = 270;
        centreY_ = orbitY(angle_);
        dir = 1;
        if (duplicate) {
            g.removeClip(*this);
            return;
        }
        g.autoScroll = this;
    }

protected:
    void act() override
    {
        Game& g = game();
        Camera& c = g.cam;
        Layer* l2 = g.level2();
        if (modeAi == 0 || modeAi == 1) {
            // Right, 1 px a frame, up to the level's right edge.
            double d = -1;
            const double lim = c.camW - 160;
            const double dis = c.camX + lim + d;
            if (dis * dis > lim * lim) d -= dis >= 0 ? dis - lim : dis + lim;
            double v = 0;
            if (modeAi == 0) {
                angle_ = (angle_ + 2) % 360;
                const int oy = orbitY(angle_);
                v = oy - centreY_;
                centreY_ = oy;
            } else if (++timer >= 60) {
                v = dir;
                if (timer == 140) {
                    dir *= -1;
                    timer = 0;
                }
            }
            c.autoSpd = d;
            c.autoVit = v;
            if (l2) {
                l2->spd = modeAi == 0 ? -d : 0; // mode 1 leaves layer 2's x alone
                l2->vit = -v;
            }
        } else if (l2) {
            l2->spd = 0;
            l2->vit = l2->posY - 1 > 0 ? -1 : -l2->posY;
        }
    }

    void collide() override {}

    void step() override
    {
        if (Layer* l2 = game().level2()) {
            l2->prevSpd = l2->spd;
            l2->posX += l2->spd;
            l2->prevVit = l2->vit;
            l2->posY += l2->vit;
        }
    }

private:
    // orbit(angle)'s pos_y: int(rayon * sin(angle)), rayon 20.
    static int orbitY(int angle) { return asInt(20 * std::sin(angle * 3.141592653589793 / 180)); }

    int angle_ = 270;
    int centreY_ = 0;
};

} // namespace

std::unique_ptr<Actor> makeSky(Game& game, int graph)
{
    switch (graph) {
    case 336: return std::make_unique<Spiny>(game);
    case 363: return std::make_unique<Lakitu>(game);
    case 364: return std::make_unique<Cloud>(game);
    case 377: return std::make_unique<Cannon>(game);
    case 378: return std::make_unique<Generator>(game);
    case 380: return std::make_unique<AutoScroll>(game);
    case 384: return std::make_unique<AutoScroll2>(game);
    default: return nullptr;
    }
}

} // namespace smf2
