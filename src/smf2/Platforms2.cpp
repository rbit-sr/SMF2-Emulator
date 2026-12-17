// More platforms and their riders:
//   tyle362    two-block platform swinging along an arc (half-height ellipse,
//              radius 100); on even columns it carries a hammer_bro. Bumping
//              it from below knocks off whatever stands on it.
//   hammer_bro throws a hammer every 20 frames; collides only with platforms
//   hammer     arcs down, hurts Mario (even a star Mario)
//   tyle367    a walking 40x34 enemy you can ride; its sides hurt
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>
#include <cmath>
#include <numbers>

namespace smf2 {

namespace {

constexpr double T = kTileSize;

// Hit_box attached inside tyle362 (Type 6): bounces for three frames and
// calls Die(5) on anything over it. Its tile writes in the original land on
// the platform's flat graph/map arrays and change nothing, so only the clip
// of the block it replaced is put back: straight into the platform's slot
// for it (slot belongs to the platform, so it is only touched while the
// platform is alive).
class PlatformHitBox final : public Entity {
public:
    PlatformHitBox(Game& g, Entity& platform, double relX, Ref<>& slot)
        : Entity{g}, platform_{&platform}, slot_{&slot}, relX_{relX}
    {
    }

    std::string_view clipName() const override { return "Hit_box"; }

    void init() override
    {
        game().pushProcess(*this);
        relY_ = -3;
        step_ = -1;
        frame = 6 + 2;
        place();
    }

    void ai() override
    {
        static constexpr std::array<int, 3> kBounce = {-3, 4, 2};
        if (++step_ == 3) {
            Game& g = game();
            g.removeProcess(*this);
            if (Entity* p = platform_.get()) {
                Prop* tile = g.spawn(std::make_unique<Prop>(g, "Tyle66"));
                tile->x = p->x + relX_;
                tile->y = p->y;
                *slot_ = tile;
            }
            g.removeClip(*this);
        } else {
            relY_ += kBounce[static_cast<size_t>(step_)];
        }
        place();
    }

    void spritesCol(Entity& o) override
    {
        Entity* p = platform_.get();
        if (!p) return;
        const double dx = relX_ + p->x + 10 - (o.x + o.moveX + o.w / 2);
        const double hw = 10 + o.w / 2;
        if (!(dx * dx < hw * hw)) return;
        const double dy = relY_ + p->y + 10 - (o.y + o.moveY + o.h / 2);
        const double hh = 10 + o.h / 2;
        if (dy * dy < hh * hh && o.currentMode > 0) o.die(5);
    }

private:
    void place()
    {
        if (Entity* p = platform_.get()) {
            x = p->x + relX_;
            y = p->y + relY_;
        }
    }

    Ref<> platform_;
    Ref<>* slot_; // the platform's tiles_[side]
    double relX_;
    double relY_ = 0;
    int step_ = -1;
};

class Hammer final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        setClip("hammer");
        game().pushProcess(*this);
        w = 20;
        h = 20;
        currentMode = 0;
        mode = 0;
        spd = dir;
        slope = 0;
        type = 5;
        jump = 5;
        action = 0;
        timer = 0;
        frame = action + 3 + lr;
    }

    bool die(int dieType) override
    {
        if (dieType < 5) {
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action = 0;
            step();
            becomeDead();
            currentMode = 0;
        }
        return false;
    }

protected:
    void act() override
    {
        if (!nearCamera()) {
            vanish();
            return;
        }
        mode = game().level()->defaultMode + 1;
        action = 0;
        if (vit < 8) vit += 2;
        moveX = spd;
        moveY = vit;
        jump = 5;
        slope = 0;
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 3 + lr;
    }

    void touch(Entity& obj) override
    {
        if (!overlaps(obj, 10, 10, 10, 10)) return;
        if (obj.currentMode > 0 && obj.type == 1) obj.die(1);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
        if (currentMode != mode) currentMode = mode;
    }
};

class HammerBro final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        setClip("hammer_bro");
        game().pushProcess(*this);
        w = 40;
        h = 20;
        currentMode = 0;
        mode = 0;
        spd = 0;
        vit = 0;
        lr = -1;
        slope = 0;
        type = 5;
        jump = 5;
        action = 0;
        timer = 0;
        frame = action + 3 + lr;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = moveX > 0 ? 2 : -2;
            vit = -10;
            action = 3;
            step();
            becomeDead();
            platformsDeleted_ = true; // delete Level_col
        } else if (dieType == 2) {
            spawnCoin(g, x + 10 + moveX - 7, y + 10 + moveY - 10);
            vanish();
        } else {
            g.effect("Explode", x + 10 + moveX - 30, y + 10 + moveY - 17); // no sound
            vanish();
        }
        if (auto* c = dynamic_cast<Actor*>(carrier.get())) c->modeAi = 0;
        currentMode = 0;
        return false;
    }

protected:
    void act() override
    {
        Game& g = game();
        mode = g.level()->defaultMode + 1;
        action = 0;
        if (vit < 10) vit += 2;
        if (++timer == 20) {
            auto hm = std::make_unique<Hammer>(g);
            hm->x = x;
            hm->y = y;
            hm->vit = -10;
            hm->dir = -4;
            hm->lr = -1;
            g.spawn(std::move(hm));
            lr *= -1;
            timer = 0;
        }
        moveX = spd;
        moveY = vit;
        jump = 5;
        slope = 0;
    }

    // Level_col(): only the platforms.
    void collide() override
    {
        if (platformsDeleted_) return;
        Game& g = game();
        for (size_t i = 0; i < g.platforms().size(); ++i) {
            if (!alive()) return;
            if (Entity* p = g.platforms()[i]->entity(); p && p->alive()) p->platformCol(*this);
        }
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 3 + lr;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 20, 6, 20, 14, &dx)) return;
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
        if (currentMode != mode) currentMode = mode;
    }

private:
    bool platformsDeleted_ = false;
};

class ArcPlatform final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle362");
        g.pushProcess(*this);
        g.pushPlatform(*this);
        claimSpawn();
        modeAi = spawnX % 2 != 0 ? 0 : 1;
        w = 40;
        h = 20;
        angle_ = 174;
        centerX_ = x + 20 + 100;
        centerY_ = y + 10;
        orbit();
        dir = -3;
        spd = 0;
        y = centerY_ - 10 + j_;
        x = centerX_ - 20 + i_;
        timer = 0;
        for (int k = 0; k < 2; ++k) {
            Prop* t = g.spawn(std::make_unique<Prop>(g, "Tyle66"));
            t->depth = depth + 1 + k; // children of the platform clip
            tiles_[static_cast<size_t>(k)] = t;
        }
        placeTiles();
        if (modeAi == 1) {
            auto bro = std::make_unique<HammerBro>(g);
            bro->x = x;
            bro->y = y - 20;
            bro->carrier = this;
            HammerBro* b = g.spawn(std::move(bro));
            b->depth = g.getDepth(0);
            bro_ = b;
        }
        cooldown_ = 0;
        frame = 1;
    }

    void platformCol(Entity& obj) override
    {
        const double dx = x + moveX + 20 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 20 + obj.w / 2;
        if (!(dx * dx < rx * rx)) return;
        double dy = y + moveY + 10 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 10 + obj.h / 2;
        if (!(dy * dy <= ry * ry || (obj.y + obj.h == y && obj.vit > 0))) return;
        dy = y + 10 - (obj.y + obj.h / 2);
        if (dy * dy < ry * ry) {
            obj.spd = 0;
            obj.moveX = dx >= 0 ? x + moveX - (obj.x + obj.w) : x + moveX + 40 - obj.x;
            return;
        }
        obj.moveY = dy >= 0 ? y + moveY - (obj.y + obj.h) : y + moveY + 20 - obj.y;
        if (obj.y + obj.h <= y) {
            obj.moveX += moveX;
            obj.jump = 0;
            obj.slope = 0;
            obj.vit = moveY >= 0 ? moveY : 0;
        } else if (obj.vit <= 0) {
            obj.vit = 0;
            if (cooldown_ == 0) {
                Game& g = game();
                const size_t side = dx >= 0 ? 0 : 1;
                if (Entity* t = tiles_[side].get()) g.removeClip(*t);
                PlatformHitBox* hb = g.spawn(std::make_unique<PlatformHitBox>(g, *this, side * T, tiles_[side]));
                hb->depth = depth + 1 + static_cast<int>(side) + 1;
                cooldown_ = 5;
            }
        }
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera(20, 10, 144440, 52900)) {
            g.level()->setGraph(spawnY, spawnX, 362);
            if (modeAi == 1) {
                if (Entity* b = bro_.get()) {
                    g.removeProcess(*b);
                    g.removeClip(*b);
                }
            }
            for (auto& t : tiles_)
                if (Entity* e = t.get()) g.removeClip(*e);
            vanish();
            return;
        }
        if (cooldown_ > 0) --cooldown_;
        if ((timer += asInt(spd * (dir / 3))) == 168) {
            timer = 0;
            dir *= -1;
        }
        if (spd < dir) ++spd;
        else if (spd > dir) --spd;
        angle_ += spd;
        angle_ -= asInt(angle_ / 360) * 360;
        orbit();
        moveY = centerY_ + j_ - 10 - y;
        moveX = centerX_ + i_ - 20 - x;
    }

    void collide() override {}

    void step() override
    {
        y += moveY;
        x += moveX;
        placeTiles();
    }

private:
    void orbit()
    {
        const double a = angle_ * std::numbers::pi / 180;
        i_ = asInt(100 * std::cos(a));
        j_ = asInt(100 * std::sin(a) / 2);
    }
    void placeTiles()
    {
        for (size_t k = 0; k < 2; ++k) {
            if (Entity* t = tiles_[k].get()) {
                t->x = x + static_cast<double>(k) * T;
                t->y = y;
            }
        }
    }

    double angle_ = 174;
    double centerX_ = 0;
    double centerY_ = 0;
    int i_ = 0;
    int j_ = 0;
    int cooldown_ = 0; // Frame
    std::array<Ref<>, 2> tiles_;   // Obj_list[0..1] (a hit box puts its block back here)
    Ref<> bro_;                    // Obj_list[2]
};

// tyle367: walks at dir (-4), turning at walls; check_col runs inside ai().
// col(): ride on top, die from the sides. _type 11 and no sprites_col.
class Walker final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle367");
        g.pushProcess(*this);
        g.pushPlatform(*this);
        if (!generated) {
            claimSpawn();
            dir = -4;
            vit = 0;
            lr = -1;
        }
        w = 40;
        h = 34;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = dir;
        slope = 0;
        type = 11;
        jump = 5;
        anim_ = 0;
        frame = look();
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            if (dieType != 6) {
                spd = lr > 0 ? 2 : -2;
                vit = -10;
            } else {
                spd = 0;
                vit = 0;
            }
            anim_ = 0;
            step();
            becomeDead();
        } else if (dieType == 2) {
            spawnCoin(g, x + 20 + moveX - 7, y + 20 + moveY - 10);
            vanish();
        } else {
            g.effect("Explode", x + 20 + moveX - 30, y + 20 + moveY - 17); // no sound
            vanish();
        }
        currentMode = 0;
        return false;
    }

    void platformCol(Entity& obj) override
    {
        const double dx = x + 20 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 20 + obj.w / 2;
        if (!(dx * dx < rx * rx)) return;
        const double dy = y + moveY + 20 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 20 + obj.h / 2;
        if (!(dy * dy <= ry * ry || (obj.y + obj.h == y && obj.vit > 0))) return;
        if (obj.y + obj.h <= y) {
            obj.moveY = y + moveY - (obj.y + obj.h);
            obj.moveX += moveX;
            obj.jump = 0;
            obj.slope = 0;
            obj.vit = moveY >= 0 ? moveY : 0;
        } else {
            obj.die(1);
        }
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera(20, 20)) {
            respawnLater(367);
            return;
        }
        mode = g.level()->defaultMode + 1;
        anim_ = (anim_ + 1) % 8;
        if (spd != dir) {
            spd = dir *= -1;
            lr *= -1;
        }
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
        standardLevelCol();
    }

    void collide() override {} // no Level_col(): it ran in ai()
    void checkCol(Layer* L) override { probeBoxTall(L); }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = look();
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = look();
        if (currentMode != mode) currentMode = mode;
    }

private:
    int look() const { return 3 + lr + anim_ / 4; }
    int anim_ = 0; // Frame
};

} // namespace

std::unique_ptr<Actor> makePlatform2(Game& game, int graph)
{
    switch (graph) {
    case 362: return std::make_unique<ArcPlatform>(game);
    case 367: return std::make_unique<Walker>(game);
    default: return nullptr;
    }
}

} // namespace smf2
