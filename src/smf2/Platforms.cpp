// Platforms (members of _root.Plaforms, collided through col(obj) by the
// player) and the chained objects:
//   Tyle302  three platforms on chains turning around a block
//   tyle345  a spiked ball on a chain turning around a block (not a platform)
//   Tyle356  one platform on a chain turning around a block
//   tyle357  a platform moving left/right (even column) or up/down (odd)
//   Tyle358  a platform that falls a while after being stepped on
//   tyle359  a platform on a chain that swings when stood on
//   tyle360  a platform floating on water
//   tyle310  a key (carried; a platform to stand on)
//   tyle361  a springboard (carried)
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace smf2 {

namespace {

// The landing test shared by every col(): obj comes down onto a top edge at
// topY whose horizontal centre is cx, half width hw, moving by (mvx, mvy).
bool landOnTop(Entity& obj, double cx, double hw, double topY, double mvx, double mvy)
{
    const double dx = cx - (obj.x + obj.moveX + obj.w / 2);
    const double rx = hw + obj.w / 2;
    if (!(dx * dx < rx * rx)) return false;
    const double dy = topY + mvy + 7 - (obj.y + obj.moveY + obj.h / 2);
    const double ry = 7 + obj.h / 2;
    if (!(dy * dy <= ry * ry || (obj.y + obj.h == topY && obj.vit > 0))) return false;
    if (!(obj.y + obj.h <= topY)) return false;
    obj.moveY = topY + mvy - (obj.y + obj.h);
    obj.moveX += mvx;
    obj.jump = 0;
    obj.slope = 0;
    obj.vit = mvy >= 0 ? mvy : 0;
    return true;
}

// Base of the chain objects: a centre, a list of Chain_link clips, and the
// orbit(angle) helper (pos = int(radius * cos/sin)).
class Chained : public Actor {
protected:
    using Actor::Actor;

    Prop* link(int linkFrame)
    {
        Game& g = game();
        Prop* p = g.spawn(std::make_unique<Prop>(g, "Chain_link"));
        p->depth = g.getDepth(0);
        p->frame = linkFrame;
        links_.emplace_back(p);
        return p;
    }
    // Obj_list[i]; a removed link reads and writes a scratch clip (in AS,
    // properties of an undefined reference go nowhere).
    Entity& at(size_t i)
    {
        if (Entity* e = links_[i].get()) return *e;
        if (!scratch_) scratch_ = std::make_unique<Prop>(game(), "");
        return *scratch_;
    }
    void removeLinks()
    {
        for (auto& l : links_) {
            if (Entity* e = l.get()) game().removeClip(*e);
        }
    }
    void orbit(double angle, double radius)
    {
        const double a = angle * std::numbers::pi / 180;
        posX_ = asInt(radius * std::cos(a));
        posY_ = asInt(radius * std::sin(a));
    }
    // angle = (angle += step) - int(angle / 360) * 360 (int() of the new angle)
    static double wrap(double a) { return a - asInt(a / 360) * 360; }

    std::vector<Ref<>> links_; // Obj_list
    std::unique_ptr<Prop> scratch_;
    double centerX_ = 0;
    double centerY_ = 0;
    double posX_ = 0;
    double posY_ = 0;
    double angle_ = 0;
    int fade_ = 0; // Frame: the links fade in (alpha += 10)
};

// Tyle302 (three arms, Obj_list 0-8 chain, 9-11 platforms) and Tyle356 (one
// arm: Obj_list 0-2 chain, 3 the platform).
class Wheel final : public Chained {
public:
    Wheel(Game& g, int arms) : Chained{g}, arms_{arms} {}

    void init() override
    {
        Game& g = game();
        setClip(arms_ == 3 ? "Tyle302" : "Tyle356");
        g.pushProcess(*this);
        g.pushPlatform(*this);
        claimSpawnSolid();
        modeAi = spawnX % 2 != 0 ? -3 : 3;
        angle_ = arms_ == 3 ? 0 : 270;
        centerX_ = x + 10;
        centerY_ = y + 10;
        moves_.assign(static_cast<size_t>(arms_), {0, 0});
        const int chain = arms_ * 3;
        for (int i = 0; i < chain; ++i) {
            Prop* p = link(2);
            orbit(angle_ + (i / 3) * 120, chainRadius(i));
            p->x = centerX_ + posX_ - 10;
            p->y = centerY_ + posY_ - 10;
            p->alpha = 0;
        }
        for (int k = 0; k < arms_; ++k) {
            Prop* p = link(3);
            orbit(angle_ + k * 120, 60);
            p->x = centerX_ + posX_ - 30;
            p->y = centerY_ + posY_ - 10;
            p->alpha = 0;
        }
        fade_ = 0;
    }

    void platformCol(Entity& obj) override
    {
        if (arms_ == 3) {
            // The whole wheel first (100px around the centre), then each platform.
            const double dx = x + 10 - (obj.x + obj.moveX + obj.w / 2);
            const double rx = 100 + obj.w / 2;
            if (!(dx * dx < rx * rx)) return;
            const double dy = y + 10 - (obj.y + obj.moveY + obj.h / 2);
            const double ry = 100 + obj.h / 2;
            if (!(dy * dy < ry * ry)) return;
            if (!(obj.currentMode > 0)) return;
        }
        for (int k = 0; k < arms_; ++k) {
            Entity& p = at(static_cast<size_t>(arms_ * 3 + k));
            moveX = moves_[static_cast<size_t>(k)][0];
            moveY = moves_[static_cast<size_t>(k)][1];
            landOnTop(obj, p.x + 30, 30, p.y, moveX, moveY);
        }
    }

protected:
    void act() override
    {
        if (nearCamera()) {
            if (fade_ < 100) fade_ += 10;
            angle_ = wrap(angle_ += modeAi);
            const int chain = arms_ * 3;
            for (int i = 0; i < chain; ++i) {
                orbit(angle_ + (i / 3) * 120, chainRadius(i));
                Entity& p = at(static_cast<size_t>(i));
                p.x = centerX_ + posX_ - 10;
                p.y = centerY_ + posY_ - 10;
                p.alpha = fade_;
            }
            for (int k = 0; k < arms_; ++k) {
                orbit(angle_ + k * 120, 60);
                Entity& p = at(static_cast<size_t>(chain + k));
                auto& m = moves_[static_cast<size_t>(k)];
                m[1] = centerY_ + posY_ - 10 - p.y;
                m[0] = centerX_ + posX_ - 30 - p.x;
                p.alpha = fade_;
            }
            if (arms_ == 1) {
                moveX = moves_[0][0];
                moveY = moves_[0][1];
            }
        } else {
            if (!generated) game().level()->setGraph(spawnY, spawnX, arms_ == 3 ? 302 : 356);
            game().removeProcess(*this);
            removeLinks();
            game().removeClip(*this);
        }
    }

    void collide() override {}

    void step() override
    {
        const int chain = arms_ * 3;
        for (int k = 0; k < arms_; ++k) {
            Entity& p = at(static_cast<size_t>(chain + k));
            const auto& m = moves_[static_cast<size_t>(k)];
            // Tyle356 moves its platform by its own move_x/y (the same values).
            p.y += arms_ == 1 ? moveY : m[1];
            p.x += arms_ == 1 ? moveX : m[0];
        }
    }

private:
    // rayon = 20 * (i + 1) - int(i / 3) * 60: 20, 40, 60 along each arm.
    static double chainRadius(int i) { return 20.0 * (i + 1) - (i / 3) * 60; }

    // spawn cell, solid pivot, and the move to the top
    void claimSpawnSolid()
    {
        Game& g = game();
        rememberSpawnTile();
        g.level()->setTile(spawnY, spawnX, 0, kColSolid); // the pivot cell becomes solid
        g.swapToTop(*this);
    }

    int arms_;
    std::vector<std::array<double, 2>> moves_; // Mouvement_x / Mouvement_y
};

// tyle345: a spiked ball (Obj_list[2], 40x40) on a two-link chain.
class BallAndChain final : public Chained {
public:
    using Chained::Chained;

    void init() override
    {
        Game& g = game();
        setClip("tyle345");
        g.pushProcess(*this);
        if (!generated) {
            rememberSpawnTile();
            g.level()->setTile(spawnY, spawnX, 0, kColSolid); // the pivot cell becomes solid
        }
        modeAi = spawnX % 2 != 0 ? -2 : 2;
        angle_ = 270;
        centerX_ = x + 10;
        centerY_ = y + 10;
        for (int i = 0; i < 2; ++i) {
            Prop* p = link(1);
            orbit(angle_, 20.0 * (i + 1));
            p->x = centerX_ + posX_ - 10;
            p->y = centerY_ + posY_ - 10;
        }
        Prop* ball = link(9);
        orbit(angle_, 70);
        ball->x = centerX_ + posX_ - 20;
        ball->y = centerY_ + posY_ - 20;
    }

protected:
    void act() override
    {
        // Its centre is 50px in, unlike the usual 10.
        if (nearCamera(50, 50)) {
            angle_ = wrap(angle_ += modeAi);
            for (int i = 0; i < 2; ++i) {
                orbit(angle_, 20.0 * (i + 1));
                Entity& p = at(static_cast<size_t>(i));
                p.x = centerX_ + posX_ - 10;
                p.y = centerY_ + posY_ - 10;
            }
            orbit(angle_, 70);
            Entity& ball = at(2);
            ball.x = centerX_ + posX_ - 20;
            ball.y = centerY_ + posY_ - 20;
        } else {
            if (!generated) game().level()->setGraph(spawnY, spawnX, 345);
            game().removeProcess(*this);
            removeLinks();
            game().removeClip(*this);
        }
    }

    void collide() override {}

    void touch(Entity& obj) override
    {
        Entity& ball = at(2);
        const double dx = ball.x + 20 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 20 + obj.w / 2;
        if (!(dx * dx < rx * rx)) return;
        const double dy = ball.y + 20 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 18 + obj.h / 2;
        if (dy * dy < ry * ry && obj.currentMode > 0 && obj.type == 1) obj.die(1);
    }
};

// tyle357 / Tyle358: 100x14 platforms.
class FloatingPlatform final : public Actor {
public:
    FloatingPlatform(Game& g, bool falls) : Actor{g}, falls_{falls} {}

    void init() override
    {
        Game& g = game();
        setClip(falls_ ? "Tyle358" : "tyle357");
        g.pushProcess(*this);
        g.pushPlatform(*this);
        rememberSpawnTile();
        g.level()->setGraph(spawnY, spawnX, 0);
        g.swapToTop(*this);
        modeAi = spawnX % 2 != 0 ? 1 : 0;
        vit = 0;
        spd = 0;
        timer = 0;
        i_ = 0;
        dir = 2;
        action = 0;
    }

    void platformCol(Entity& obj) override
    {
        if (landOnTop(obj, x + 50, 50, y, moveX, moveY) && falls_) action = 1;
    }

protected:
    void act() override
    {
        const Camera& cam = game().cam;
        const double dx = x + 50 - (-cam.camX + 160);
        const double dy = y + 7 - (-cam.camY + 120);
        if (dx * dx < 96100 && dy * dy < 61000) {
            if (falls_) {
                if (action == 1 && ++timer > 15 && vit < 10) vit += 2;
            } else {
                i_ = (i_ + 1) % 2;
                if (++timer == 60) {
                    timer = 0;
                    dir *= -1;
                }
                double& v = modeAi == 0 ? spd : vit;
                const double target = modeAi == 0 ? dir : -dir;
                if (v < target) v += i_;
                else if (v > target) v -= i_;
            }
            moveX = spd;
            moveY = vit;
        } else {
            game().level()->setGraph(spawnY, spawnX, falls_ ? 358 : 357);
            vanish();
        }
    }

    void collide() override {}

    void step() override
    {
        y += moveY;
        x += moveX;
    }

private:
    bool falls_;
    int i_ = 0;
};

// tyle359: a platform at the end of a 100px chain hanging from a block; it
// swings while something stands on it.
class Swing final : public Chained {
public:
    using Chained::Chained;

    void init() override
    {
        Game& g = game();
        setClip("tyle359");
        g.pushProcess(*this);
        g.pushPlatform(*this);
        rememberSpawnTile();
        g.level()->setTile(spawnY, spawnX, 0, kColSolid); // the pivot cell becomes solid
        g.swapToTop(*this);
        modeAi = spawnX % 2 != 0 ? -3 : 3;
        angle_ = 0;
        centerX_ = x + 10;
        centerY_ = y + 10;
        for (int i = 0; i < 5; ++i) {
            Prop* p = link(2);
            orbit(angle_ - 90, 20.0 * (i + 1));
            p->x = centerX_ + posX_ - 10;
            p->y = centerY_ + posY_ - 10;
            p->alpha = 0;
        }
        Prop* p = link(3);
        orbit(angle_ - 90, 100);
        p->x = centerX_ + posX_ - 30;
        p->y = centerY_ + posY_ - 10;
        p->alpha = 0;
        fade_ = 0;
        spd = 0;
        i_ = 0;
        vit = 0;
        lr = 1;
        side_ = 0;
    }

    void platformCol(Entity& obj) override
    {
        Entity& p = at(5);
        if (landOnTop(obj, p.x + 30, 30, p.y, moveX, moveY)) action = 1;
    }

protected:
    void act() override
    {
        if (nearCamera()) {
            i_ = (i_ + 1) % 4; // the clip's i (the loop below uses a local)
            if (fade_ < 100) fade_ += 10;
            double target = 0;
            const int side = asInt(angle_ / 180) != 0 ? -1 : 1;
            if (vit <= 0 && lr != side) {
                i_ = 0;
                lr = side;
                vit = 0;
                side_ = 0;
            }
            if (action == 1) {
                vit += spd * side;
                target = lr * 3;
                side_ = 1;
            } else if (side_ == 1) {
                if (lr != side) vit += spd * side;
                target = lr * 3;
            }
            if (spd < target) spd += i_ / 3;
            else if (spd > target) spd -= i_ / 3;
            angle_ = wrap(angle_ += spd + 360);
            for (int i = 0; i < 5; ++i) {
                orbit(angle_ - 90, 20.0 * (i + 1));
                Entity& p = at(static_cast<size_t>(i));
                p.x = centerX_ + posX_ - 10;
                p.y = centerY_ + posY_ - 10;
                p.alpha = fade_;
            }
            orbit(angle_ - 90, 100);
            Entity& p = at(5);
            moveY = centerY_ + posY_ - 10 - p.y;
            moveX = centerX_ + posX_ - 30 - p.x;
            p.alpha = fade_;
            action = 0;
        } else {
            if (!generated) game().level()->setGraph(spawnY, spawnX, 359);
            game().removeProcess(*this);
            removeLinks();
            game().removeClip(*this);
        }
    }

    void collide() override {}

    void step() override
    {
        Entity& p = at(5);
        p.y += moveY;
        p.x += moveX;
    }

private:
    int i_ = 0;
    int side_ = 0;
};

// tyle360: a 60x14 platform that sinks a little when stood on and floats
// back up; it falls until it reaches water.
class WaterPlatform final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle360");
        g.pushProcess(*this);
        g.pushPlatform(*this);
        rememberSpawnTile();
        g.level()->setGraph(spawnY, spawnX, 0);
        g.swapToTop(*this);
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        mode = 0;
        currentMode = 0;
        y += 20;
        w = 60;
        h = 14;
        vit = 0;
        spd = 0;
        timer = 0;
        action = 0;
        side_ = 0;
        frame = spawnX % 2 != 0 ? 2 : 1;
    }

    void platformCol(Entity& obj) override
    {
        if (landOnTop(obj, x + 30, 30, y - 7, moveX, moveY)) action = 1;
    }

protected:
    void act() override
    {
        const Camera& cam = game().cam;
        const double dx = x + 50 - (-cam.camX + 160);
        const double dy = y + 7 - (-cam.camY + 120);
        if (dx * dx < 96100 && dy * dy < 61000) {
            static constexpr std::array<int, 12> kBob = {0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, -1};
            mode = game().level()->defaultMode + 1;
            if (currentMode > 24) {
                if (action == 0) {
                    if (side_ == 1) {
                        if (++i_ < 12) {
                            vit = kBob[static_cast<size_t>(i_)];
                        } else {
                            side_ = 0;
                            vit = -2;
                        }
                    } else if (vit > -2) {
                        --vit;
                    }
                } else {
                    i_ = -1;
                    side_ = 0;
                    if (vit < 1) ++vit;
                }
            } else if (vit < 8) {
                vit += 2;
            }
            moveX = spd;
            moveY = vit;
            action = 0;
            jump = 5;
            slope = 0;
            Layer* previous = layer;
            layer = defaultLayer;
            waterCheck(previous ? previous->other : nullptr);
            waterCheck(previous);
            if (layer != previous) waterCheck(layer);
        } else {
            game().level()->setGraph(spawnY, spawnX, 360);
            vanish();
        }
    }

    void collide() override {}

    void step() override
    {
        x += moveX;
        y += moveY;
        if (currentMode != mode) currentMode = mode;
    }

private:
    // check_col(): only looks for water (map 35 or 56) at the top and bottom centre.
    void waterCheck(Layer* L)
    {
        layerId = L;
        if (!L) return;
        constexpr double T = kTileSize;
        auto water = [L](int py, int px) {
            const int m = L->mapAt(py, px);
            return m == kColWater || m == kColLava;
        };
        double ly = y - L->posY - L->vit;
        double lx = x + moveX - L->posX - L->spd;
        int py = asInt((ly + moveY) / T);
        int px = asInt((lx + 30) / T);
        if (water(py, px) && mode < 25) mode += 25;
        ly = y + (h - 1) - L->posY - L->vit;
        lx = x + moveX - L->posX - L->spd;
        px = asInt((lx + 30) / T);
        py = asInt((ly + moveY) / T);
        if (water(py, px) && mode < 25) surface(px);
    }

    // Get_out_of_water(px, py)
    void surface(int px)
    {
        if (jump == 0) return;
        Layer& L = *layerId;
        const int row = asInt((y + moveY - L.posY - L.vit) / kTileSize);
        const double top = row * kTileSize + kTileSize + L.posY + L.vit;
        if (L.mapAt(row, px) == kColWater) {
            mode += 25;
        } else if (y >= top - L.vit) {
            i_ = -1;
            side_ = 1;
            vit = 0;
            moveY = top - y;
            mode += 25;
        }
    }

    int i_ = 0;
    int side_ = 0;
};

// tyle310 (key) and tyle361 (springboard): carried by Mario, stood on via
// col(). Both are _root.Plaforms members.
class Carryable final : public Actor {
public:
    Carryable(Game& g, bool spring) : Actor{g}, spring_{spring} {}

    void init() override
    {
        Game& g = game();
        setClip(spring_ ? "tyle361" : "tyle310");
        g.pushProcess(*this);
        g.pushPlatform(*this);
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
        type = spring_ ? 5 : 9;
        jump = 5;
        if (spring_) {
            i_ = 5;
            action = 2;
            frame = action;
        } else {
            frame = 3 + lr;
        }
    }

    void heldMove(int frameId) override
    {
        if (Entity* c = carrier.get()) {
            lr = c->lr - 1;
            if (!spring_) frame = 3 + lr;
        }
        carriedMove(frameId, false);
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = -300;
        eater.holdingType = 2;
        eater.holdingId = spring_ ? 361 : 310;
        frame = spring_ ? action : 3 + lr;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    void platformCol(Entity& obj) override
    {
        const double dx = x + moveX + 10 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 10 + obj.w / 2;
        if (!(dx * dx <= rx * rx)) return;
        const double dy = y + moveY + 10 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 10 + obj.h / 2;
        if (!(spring_ ? dy * dy <= ry * ry : dy * dy < ry * ry)) return;
        if (!(obj.currentMode > 0) || obj.type != 1 || carrier) return;
        if (!spring_) {
            if (obj.y + obj.h <= y) {
                obj.moveY = y - (obj.y + obj.h);
                obj.vit = 0;
                obj.jump = 0;
                obj.slope = 0;
                return;
            }
        } else if (obj.y + obj.h <= y + 5) {
            obj.moveY = y + moveY + 5 - (obj.y + obj.h);
            if (obj.currentMode < 25) {
                obj.vit = -14;
                if (game().input().up) {
                    obj.vit = -18;
                    game().effect("Jump_sus", 0, 0);
                }
            } else {
                obj.vit = -8;
            }
            i_ = -1;
            return;
        }
        if (obj.getObject()) {
            obj.holding = this;
            vit = 0;
            spd = 0;
            lr = dx >= 0 ? 1 : -1;
            moveX = 0;
            moveY = 0;
        }
    }

    bool die(int dieType) override
    {
        if (Entity* c = carrier.get()) {
            c->holding = nullptr;
            carrier = nullptr;
        }
        if (dieType == 5) {
            vit = -10;
        } else if (!spring_ || dieType > 2) {
            game().effect("Explode", x + 10 + moveX - 30, y + 10 + moveY - 17);
            vanish();
        }
        return false;
    }

protected:
    void act() override
    {
        if (carrier) return;
        if (nearCamera()) {
            mode = game().level()->defaultMode + 1;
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
            if (spring_) {
                static constexpr std::array<int, 4> kSquash = {3, 4, 3, 2};
                if (++i_ < 4) action = kSquash[static_cast<size_t>(i_)];
            }
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            jump = 5;
            slope = 0;
            standardLevelCol(); // called from ai(): these have no Level_col
        } else {
            respawnLater(spring_ ? 361 : 310);
        }
    }

    void collide() override {}

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = spring_ ? action : 3 + lr;
        if (currentMode != mode) currentMode = mode;
    }

private:
    bool spring_;
    int i_ = 0;
};

} // namespace

std::unique_ptr<Actor> makePlatform(Game& game, int graph)
{
    switch (graph) {
    case 302: return std::make_unique<Wheel>(game, 3);
    case 356: return std::make_unique<Wheel>(game, 1);
    case 345: return std::make_unique<BallAndChain>(game);
    case 357: return std::make_unique<FloatingPlatform>(game, false);
    case 358: return std::make_unique<FloatingPlatform>(game, true);
    case 359: return std::make_unique<Swing>(game);
    case 360: return std::make_unique<WaterPlatform>(game);
    case 310: return std::make_unique<Carryable>(game, false);
    case 361: return std::make_unique<Carryable>(game, true);
    default: return nullptr;
    }
}

} // namespace smf2
