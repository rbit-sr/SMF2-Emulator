// Power-ups: Tyle303 mushroom, tyle304 flower, tyle305 feather, Tyle306 star,
// and Reserve_power_up (the item dropped from the reserve box).
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Mario.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <cmath>
#include <numbers>

namespace smf2 {

namespace {

enum class Power { Mushroom = 1, Flower = 2, Feather = 3 };

// power_up(obj) of the three suit items. The reserve item's copy of the
// flower differs in one test (Mario_Suit > 1 instead of > 6, so riding Yoshi
// as small Mario also stores a mushroom).
void givePower(Game& g, Entity& obj, Power p, bool reserveCopy)
{
    int& suit = g.state.marioSuit;
    switch (p) {
    case Power::Mushroom:
        if (suit == 1 || suit == 6) {
            obj.mode += 1;
            suit += 1;
        } else {
            g.addReserve(1);
        }
        break;
    case Power::Flower:
        if (suit < 3) {
            if (suit > 1) g.addReserve(1);
            obj.mode += 3 - suit;
            suit = 3;
        } else if (suit > 5 && suit < 8) {
            if (suit > (reserveCopy ? 1 : 6)) g.addReserve(1);
            obj.mode += 8 - obj.mode;
            suit = 8;
        } else {
            g.addReserve(2);
        }
        break;
    case Power::Feather:
        if (suit < 4) {
            if (suit > 1) g.addReserve(1);
            obj.mode += 4 - suit;
            suit = 4;
        } else if (suit > 5 && suit < 9) {
            if (suit > 6) g.addReserve(1);
            obj.mode += 9 - obj.mode;
            suit = 9;
        } else {
            g.addReserve(3);
        }
        break;
    }
    g.sound("mario_power_up");
}

// sprites_col() of the items: the own box without move_x/y.
bool itemTouches(const Entity& self, const Entity& obj)
{
    const double dx = self.x + self.w / 2 - (obj.x + obj.moveX + obj.w / 2);
    const double rx = self.w / 2 + obj.w / 2;
    if (!(dx * dx < rx * rx)) return false;
    const double dy = self.y + self.h / 2 - (obj.y + obj.moveY + obj.h / 2);
    const double ry = self.h / 2 + obj.h / 2;
    return dy * dy < ry * ry;
}

// Tyle303 / tyle304 / Tyle306: walk (the flower stands still), fall, get
// collected by Mario.
class WalkingItem final : public Actor {
public:
    enum class Kind { Mushroom, Flower, Star };
    WalkingItem(Game& g, Kind kind) : Actor{g}, kind_{kind} {}

    void init() override
    {
        Game& g = game();
        setClip(kind_ == Kind::Mushroom ? "Tyle303" : kind_ == Kind::Flower ? "tyle304" : "Tyle306");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            if (kind_ == Kind::Mushroom) {
                spd = 0;
                dir = 0;
            }
        } else if (kind_ == Kind::Mushroom) {
            dir = spd = towardsAwayFromPlayer();
        }
        if (kind_ == Kind::Star) dir = spd = towardsAwayFromPlayer();
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        slope = 0;
        if (kind_ == Kind::Flower) spd = 0;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 4;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        if (dieType == 5 && kind_ != Kind::Flower) {
            vit = -10;
        } else {
            game().effect("Explode", x + 10 + moveX - 30, y + 10 + moveY - 17);
            vanish();
        }
        return false;
    }

protected:
    void act() override
    {
        if (nearCamera()) {
            mode = game().level()->defaultMode + 1;
            if (kind_ != Kind::Flower && spd == 0) spd = dir *= -1;
            if (kind_ == Kind::Star && jump == 0) vit = -14;
            if (vit < 10) vit += 2;
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            jump = 5;
            slope = 0;
        } else {
            vanish();
        }
    }

    void touch(Entity& obj) override
    {
        if (!itemTouches(*this, obj)) return;
        if (obj.type == 1 && obj.currentMode > 0) {
            powerUp(obj);
            vanish();
        }
    }

    void powerUp(Entity& obj) override
    {
        Game& g = game();
        switch (kind_) {
        case Kind::Mushroom:
        case Kind::Flower:
            givePower(g, obj, kind_ == Kind::Mushroom ? Power::Mushroom : Power::Flower, false);
            g.addPoint(1000, false, false, true, x - 2, y - 10);
            break;
        case Kind::Star:
            g.addPoint(1000, false, false, true, x - 2, y - 10);
            giveStar(g, obj);
            break;
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        if (currentMode != mode) currentMode = mode;
    }

private:
    // dir = spd = _root.Cam.cam_obj._x + 7 >= _X + 10 ? -2 : 2
    double towardsAwayFromPlayer() const
    {
        const Entity* p = game().cam.obj;
        return (p ? p->x : kUndef) + 7 >= x + 10 ? -2 : 2;
    }

    static void giveStar(Game& g, Entity& obj)
    {
        if (obj.invincible == 0) {
            g.inv = g.spawn(std::make_unique<MarioInvincible>(g));
        } else {
            if (g.cam.obj) g.cam.obj->alpha = 100;
            if (auto* inv = static_cast<Actor*>(g.inv.get())) {
                inv->timer = 300;
                inv->modeAi = 1;
            }
        }
        obj.invincible = 2;
    }

    Kind kind_;
};

// tyle305: the feather rises, then swings down left and right along an arc
// (no tile collision).
class Feather final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle305");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            vit = 0;
        }
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        posX_ = 0;
        posY_ = 0;
        orbit(270);
        angle_ = 88;
        centerX_ = x + 10 + posX_;
        centerY_ = y + posY_;
        dir = 1;
        lr = 1;
        timer = static_cast<int>(angle_);
        frame = 3 + lr;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 4;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

protected:
    void act() override
    {
        if (nearCamera()) {
            if (vit < 2) vit += 2;
            if (vit > 0) {
                angle_ += dir * 8;
                if ((timer += 8) == 184) {
                    lr = asInt(dir *= -1);
                    timer = 0;
                }
            }
            centerY_ += vit;
            orbit(angle_);
            moveY = centerY_ + posY_ - 10 - y + (layer ? layer->vit : 0);
            moveX = centerX_ + posX_ - 10 - x + (layer ? layer->spd : 0);
        } else {
            vanish();
        }
    }

    void collide() override {}

    void touch(Entity& obj) override
    {
        if (!itemTouches(*this, obj)) return;
        if (obj.type == 1 && obj.currentMode > 0 && vit >= 0) {
            powerUp(obj);
            vanish();
        }
    }

    void powerUp(Entity& obj) override
    {
        Game& g = game();
        givePower(g, obj, Power::Feather, false);
        g.addPoint(1000, false, false, true, x - 2, y - 10);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = 3 + lr;
    }

private:
    void orbit(double angle)
    {
        const double a = angle * std::numbers::pi / 180;
        posX_ = asInt(kRadius * std::cos(a));
        posY_ = asInt(kRadius * std::sin(a) / 4);
    }

    static constexpr double kRadius = 30; // rayon
    double angle_ = 0;
    double posX_ = 0;
    double posY_ = 0;
    double centerX_ = 0;
    double centerY_ = 0;
};

} // namespace

// Reserve_power_up: falls slowly from the top of the screen, blinking.
// Mode_ai: 1 mushroom, 2 flower, 3 feather.
class ReserveItem final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        game().pushProcess(*this);
        setClip("Reserve_power_up");
        moveX = 0;
        moveY = 0;
        w = 20;
        h = 20;
        frame = modeAi + 1;
        timer = 0;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 4;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

protected:
    void act() override
    {
        if (nearCamera()) {
            moveY = 3;
            if (++timer == 3) {
                visible = !visible;
                timer = 0;
            }
        } else {
            vanish();
        }
    }

    void collide() override {}

    void touch(Entity& obj) override
    {
        if (!itemTouches(*this, obj)) return;
        if (obj.type == 1 && obj.currentMode > 0) {
            powerUp(obj);
            vanish();
        }
    }

    void powerUp(Entity& obj) override
    {
        const Power p = modeAi == 1 ? Power::Mushroom : modeAi == 2 ? Power::Flower : Power::Feather;
        givePower(game(), obj, p, true);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
    }
};

Actor* spawnReserveItem(Game& game, int item, double x, double y)
{
    auto r = std::make_unique<ReserveItem>(game);
    r->x = x;
    r->y = y;
    r->modeAi = item;
    return game.spawn(std::move(r));
}

std::unique_ptr<Actor> makeItem(Game& game, int graph)
{
    switch (graph) {
    case 303: return std::make_unique<WalkingItem>(game, WalkingItem::Kind::Mushroom);
    case 304: return std::make_unique<WalkingItem>(game, WalkingItem::Kind::Flower);
    case 305: return std::make_unique<Feather>(game);
    case 306: return std::make_unique<WalkingItem>(game, WalkingItem::Kind::Star);
    default: return nullptr;
    }
}

} // namespace smf2
