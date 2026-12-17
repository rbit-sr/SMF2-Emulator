// Ghost house enemies:
//   Tyle339  Boo: follows Mario, stops while he faces it (no tile collision)
//   tyle340  ring of ten "Boo budies" circling (radius 100), fading in
//   tyle341  snake of five "Boo budies" bouncing diagonally between walls
//   Tyle365  Big Boo (or, on odd columns, a sliding ghost you can stomp)
//   tyle342  ghost flying straight (Mode_ai 0); Mode_ai 1 is the big one
//            tyle383 throws, hopping along the floor at Side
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

// Hurt Mario if he overlaps one of the buddies' 20x20 boxes (no star check).
void buddiesHit(Entity& obj, const Ref<>* list, size_t n)
{
    for (size_t k = 0; k < n; ++k) {
        const Entity* b = list[k].get();
        const double bx = b ? b->x : kUndef;
        const double by = b ? b->y : kUndef;
        const double dx = bx + 10 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 10 + obj.w / 2;
        if (!(dx * dx < rx * rx)) continue;
        const double dy = by + 10 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 10 + obj.h / 2;
        if (dy * dy < ry * ry) obj.die(1);
    }
}

class Boo final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("Tyle339");
        g.pushProcess(*this);
        if (!generated) claimSpawn();
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        spd = 0;
        dir = -2;
        lr = -1;
        type = 11;
        jump = asInt(y);
        action = 0;
        timer = 14;
        i_ = -1;
        j_ = -1;
        frame = action + 3 + lr;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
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
        Game& g = game();
        if (!nearCamera()) {
            respawnLater(339);
            return;
        }
        static constexpr std::array<int, 40> kBob{1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  0,  0,  0,  0,
                                         -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0,  0,  0,  0};
        const Entity* m = g.cam.obj;
        const double d = (m ? m->x : kUndef) + 7 - (x + 10);
        i_ = (i_ + 1) % 2;
        action = 3;
        vit = 0;
        if (dir != (d >= 0 ? 2 : -2)) {
            if (++timer == 15) {
                timer = 0;
                dir *= -1;
            }
        } else {
            timer = 0;
        }
        double target = dir;
        if (spd == 0) lr = asInt(dir / 2);
        const int mlr = m ? m->lr : 0;
        if ((mlr == 1 && lr == -1) || (mlr == 2 && lr == 1)) { // Mario looks at it
            target = 0;
            timer = 14;
        }
        if (spd < target) {
            spd += i_;
        } else if (spd > target) {
            spd += -i_;
        } else if (target == 0) {
            action = 0;
        } else {
            const double dy = jump - ((m ? m->y : kUndef) - 10);
            if (dy * dy > 400) {
                if (dy < 0) {
                    vit = 2;
                    j_ = -1;
                } else {
                    vit = -2;
                    j_ = 19;
                }
            } else {
                j_ = (j_ + 1) % 40;
                vit = kBob[j_];
            }
            jump += asInt(vit);
        }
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
        if (!overlaps(obj, 10, 10, 10, 10)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) hurtMario(obj);
        else if (obj.type == 4) obj.die(4);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
    }

private:
    int i_ = -1;
    int j_ = -1;
};

class BooRing final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle340");
        g.pushProcess(*this);
        if (!generated) claimSpawn();
        modeAi = spawnX % 2 != 0 ? -2 : 2;
        j_ = 0;
        angle_ = 0;
        fade_ = 0;
        for (size_t k = 0; k < kCount; ++k) {
            Prop* b = g.spawn(std::make_unique<Prop>(g, "Boo budies"));
            b->depth = g.getDepth(0);
            angle_ = std::fmod(angle_ + 30, 360.0);
            orbit(angle_);
            b->x = x + posX_;
            b->y = y + posY_;
            const int kk = static_cast<int>(k);
            b->frame = kk * 2 % 6 + 1;
            b->alpha = 0;
            boos_[k] = b;
        }
        frame = 1;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera()) {
            if (!generated) g.level()->setGraph(spawnY, spawnX, 340);
            g.removeProcess(*this);
            for (auto& b : boos_)
                if (Entity* e = b.get()) g.removeClip(*e);
            g.removeClip(*this);
            return;
        }
        if (fade_ < 100) fade_ += 4;
        angle_ += modeAi;
        angle_ -= asInt(angle_ / 360) * 360;
        j_ = (j_ + 1) % 8;
        for (size_t k = 0; k < kCount; ++k) {
            orbit(angle_ + static_cast<double>(k) * 30);
            if (Entity* b = boos_[k].get()) {
                b->x = x + posX_;
                b->y = y + posY_;
                const int kk = static_cast<int>(k);
                b->frame = kk * 2 % 6 + j_ / 4 + 1;
                b->alpha = fade_;
            }
        }
    }

    void collide() override {}

    void touch(Entity& obj) override
    {
        const double dx = x + 10 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 110 + obj.w / 2;
        if (!(dx * dx < rx * rx)) return;
        const double dy = y + 10 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 110 + obj.h / 2;
        if (!(dy * dy < ry * ry)) return;
        if (!(obj.currentMode > 0)) return;
        if (fade_ == 100 && obj.type == 1) buddiesHit(obj, boos_.data(), kCount);
    }

private:
    static constexpr size_t kCount = 10;
    void orbit(double a)
    {
        const double r = a * std::numbers::pi / 180;
        posX_ = asInt(100 * std::cos(r));
        posY_ = asInt(100 * std::sin(r));
    }

    std::array<Ref<>, kCount> boos_;
    double angle_ = 0;
    int j_ = 0;
    int fade_ = 0; // Frame: the buddies' _alpha
    int posX_ = 0;
    int posY_ = 0;
};

// tyle341: the head moves diagonally (dir, Side = +-2), bouncing off walls;
// every 5 frames the last buddy jumps to the head's position.
class BooSnake final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle341");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            lr = -1;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = dir = -2;
        vit = side_ = -2;
        slope = 0;
        type = 11;
        jump = 5;
        action = 0;
        timer = 4;
        for (size_t k = 0; k < 5; ++k) {
            Prop* b = g.spawn(std::make_unique<Prop>(g, "Boo budies"));
            b->depth = g.getDepth(0);
            b->x = x + 10.0 * static_cast<double>(k + 1);
            b->y = y + 10.0 * static_cast<double>(k + 1);
            b->frame = static_cast<int>(k) + 2;
            boos_[k] = b;
        }
        i_ = -1;
        frame = action + 3 + lr;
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
            action = 9;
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
            if (!generated) g.level()->setGraph(spawnY, spawnX, 341);
            for (auto& b : boos_)
                if (Entity* e = b.get()) g.removeClip(*e);
            vanish();
            return;
        }
        if (++timer == 5) {
            timer = 0;
            i_ = (i_ + 1) % 5;
            if (Entity* b = boos_[static_cast<size_t>(4 - i_)].get()) {
                b->y = y;
                b->x = x;
            }
        }
        if (spd != dir) {
            spd = dir *= -1;
            lr *= -1;
        }
        if (vit != side_) vit = side_ *= -1;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = 9 + lr;
    }

    void touch(Entity& obj) override
    {
        const double dx = x + 10 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 60 + obj.w / 2;
        if (!(dx * dx < rx * rx)) return;
        const double dy = y + 10 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 60 + obj.h / 2;
        if (!(dy * dy < ry * ry)) return;
        if (obj.currentMode > 0 && obj.type == 1) buddiesHit(obj, boos_.data(), boos_.size());
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
    }

private:
    std::array<Ref<>, 5> boos_;
    double side_ = -2; // Side: vertical direction
    int i_ = -1;
};

// Tyle365: Big Boo (Mode_ai 0), 80x80 around (36, 40), turning with a
// flip animation; Mode_ai 1 slides at dir * 2 and can be stomped. Entering
// frame 11 (Mode_ai 1 facing left) plays Bullet_bill (frame script).
class BigBoo final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("Tyle365");
        g.pushProcess(*this);
        if (!generated) claimSpawn();
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        modeAi = spawnX % 2 != 0 ? 1 : 0;
        currentMode = 0;
        mode = 0;
        vit = 0;
        spd = 0;
        dir = -2;
        lr = -1;
        type = 11;
        jump = asInt(y);
        action = modeAi * 9;
        timer = 14;
        i_ = -1;
        j_ = -1;
        flip_ = 0;
        frame = 0;
        show(action + 3 + lr);
    }

    bool die(int dieType) override
    {
        if (dieType == 1) {
            game().addPoint(100, true, true, true, x - 2, y - 10);
            spd = 0;
            vit = 0;
            step();
            becomeDead();
        }
        currentMode = 0;
        return false;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera(40, 10)) {
            respawnLater(365);
            return;
        }
        if (modeAi == 0) {
            static constexpr std::array<int, 40> kBob{1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  0,  0,  0,  0,
                                             -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0,  0,  0,  0};
            const Entity* m = g.cam.obj;
            const double d = (m ? m->x : kUndef) + 7 - (x + 40);
            i_ = (i_ + 1) % 2;
            action = 3;
            vit = 0;
            if (flip_ == 0) {
                if (dir != (d >= 0 ? 2 : -2)) {
                    if (++timer == 15) {
                        timer = 0;
                        dir *= -1;
                    }
                } else {
                    timer = 0;
                }
            }
            double target = dir;
            if (spd == 0 && lr != dir / 2 && flip_ == 0) {
                flip_ = 8;
                lr = asInt(dir / 2);
            }
            const int mlr = m ? m->lr : 0;
            if ((mlr == 1 && lr == -1) || (mlr == 2 && lr == 1)) {
                target = 0;
                timer = 14;
            }
            if (spd < target) {
                spd += i_;
            } else if (spd > target) {
                spd += -i_;
            } else if (target == 0) {
                action = 0;
            } else {
                const double dy = jump - ((m ? m->y : kUndef) - 40);
                if (dy * dy > 400) {
                    if (dy < 0) {
                        vit = 2;
                        j_ = -1;
                    } else {
                        vit = -2;
                        j_ = 19;
                    }
                } else {
                    j_ = (j_ + 1) % 40;
                    vit = kBob[j_];
                }
                jump += asInt(vit);
            }
            if (flip_ > 0) {
                --flip_;
                action = 6;
            }
        } else {
            spd = dir * 2;
        }
        moveX = spd;
        moveY = vit;
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        show(3 + action + lr);
    }

    void touch(Entity& obj) override
    {
        static constexpr std::array<double, 4> kX{36, 40, 30, 40};
        static constexpr std::array<double, 4> kY{40, 40, 30, 40};
        const size_t m = modeAi == 1 ? 1 : 0;
        if (!overlaps(obj, kX[m], kY[m], kX[2 + m], kY[2 + m])) return;
        if (!(obj.currentMode > 0) || obj.type != 1) return;
        if (obj.y + obj.h <= y && modeAi == 1) {
            if (obj.vit >= 0) {
                obj.moveY = y + 5 - (obj.y + obj.h);
                obj.vit = stompVit();
                hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                die(1);
            }
        } else {
            obj.die(1);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        show(action + 3 + lr);
    }

private:
    void show(int f)
    {
        if (f == 11 && frame != 11) game().sound("Bullet_bill");
        frame = f;
    }

    int i_ = -1;
    int j_ = -1;
    int flip_ = 0;
};

class Eerie final : public Actor {
public:
    using Actor::Actor;

    double side = 0; // Side: the floor for Mode_ai 1

    void init() override
    {
        Game& g = game();
        setClip("tyle342");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            side = 0;
            dir = -4;
            lr = -1;
            modeAi = 0;
        }
        w = 20 + 30 * modeAi;
        h = 20 + 40 * modeAi;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        spd = dir;
        slope = 0;
        type = 11;
        jump = 5;
        action = modeAi * 6;
        frame = action + 3 + lr;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1) {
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
        Game& g = game();
        if (!nearCamera()) {
            respawnLater(342);
            return;
        }
        if (modeAi == 0) {
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            return;
        }
        if (jump == 0 && action == 6) {
            g.sound("Bullet_bill");
            action = 9;
            dir = lr * 4;
            spd = 7 * lr;
            vit = -10;
        }
        if (spd < dir) ++spd;
        else if (spd > dir) --spd;
        if (vit < 10) vit += 2;
        jump = 5;
        if (y + h + vit > side) {
            vit = 0;
            jump = 0;
            moveY = side - (y + h);
        } else {
            moveY = vit;
        }
        moveX = spd;
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        frame = 3 + action + lr;
    }

    void touch(Entity& obj) override
    {
        if (!overlaps(obj, w / 2, h / 2, w / 2, h / 2)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) hurtMario(obj);
        else if (obj.type == 4) obj.die(4);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
    }
};

} // namespace

std::unique_ptr<Actor> makeBigEerie(Game& game, double side)
{
    auto e = std::make_unique<Eerie>(game);
    e->modeAi = 1;
    e->side = side;
    e->generated = true;
    return e;
}

std::unique_ptr<Actor> makeGhost(Game& game, int graph)
{
    switch (graph) {
    case 339: return std::make_unique<Boo>(game);
    case 340: return std::make_unique<BooRing>(game);
    case 341: return std::make_unique<BooSnake>(game);
    case 342: return std::make_unique<Eerie>(game);
    case 365: return std::make_unique<BigBoo>(game);
    default: return nullptr;
    }
}

} // namespace smf2
