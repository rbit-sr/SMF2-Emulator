// Ports of DefineSprite_374_Tyle300 (Yoshi), _614_tongue, _2343_Yoshi_Fireball
// and _2510_tyle333 (the egg Yoshi hatches from).
#include "Yoshi.h"

#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>
#include <span>
#include <cmath>

namespace smf2 {

namespace {

// table[idx] with AS semantics: undefined (NaN) for a missing or NaN index.
double at(std::span<const int> table, double idx)
{
    if (!std::isfinite(idx) || idx < 0 || idx >= static_cast<double>(table.size()) || idx != std::trunc(idx))
        return kUndef;
    return table[static_cast<size_t>(idx)];
}

// Yoshi_Fireball: one of the three a red shell turns into. _type 4, flies
// straight, no tile collision; it kills what it touches through their
// sprites_col (its own does nothing).
class YoshiFireball final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("Yoshi_Fireball");
        g.pushProcess(*this);
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 1;
        mode = 0;
        lr = asInt(spd / 5);
        slope = 0;
        type = 4;
        jump = 5;
        frame = 3 + lr;
    }

protected:
    void act() override
    {
        if (!nearCamera(10, 10, 28900, 16900)) {
            vanish();
            return;
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void collide() override {}

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = 3 + lr;
    }
};

// tyle333: lands, wobbles for 58 frames and hatches into a Yoshi.
class YoshiEgg final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle333");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            vit = 0;
        }
        const Entity* m = g.cam.obj;
        dir = (m ? m->x : kUndef) + 7 >= x + 10 ? -2 : 2;
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        slope = 0;
        jump = 5;
        i_ = -1;
        frame = 2;
    }

    bool die(int dieType) override
    {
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
        static constexpr std::array<int, 30> kMovement{2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 4, 4, 5,
                                              5, 4, 4, 5, 5, 4, 4, 6, 6, 4, 4, 6, 6, 6, 6};
        Game& g = game();
        if (!nearCamera()) {
            vanish();
            return;
        }
        mode = g.level()->defaultMode + 1;
        if (jump == 0 || i_ > -1) {
            if (i_ == 24) g.sound("yoshi");
            if (++i_ < 58) {
                eggFrame_ = kMovement[i_ / 2];
            } else {
                auto yo = std::make_unique<Yoshi>(g);
                yo->x = x + 3 + (layer ? layer->spd : 0);
                yo->y = y + (layer ? layer->vit : 0);
                yo->generated = true;
                Yoshi* raw = g.spawn(std::move(yo));
                raw->depth = g.getDepth(1);
                g.pushProcess(*raw); // pushed here, before its own script runs
                vanish();
                return;
            }
        }
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = eggFrame_;
        if (currentMode != mode) currentMode = mode;
    }

private:
    int i_ = -1;
    int eggFrame_ = 2; // Frame
};

} // namespace

// ---------------------------------------------------------------------------
// Tyle300
// ---------------------------------------------------------------------------

void Yoshi::init()
{
    Game& g = game();
    setClip("Tyle300");
    if (!generated) {
        g.pushProcess(*this);
        claimSpawn();
    }
    auto t = std::make_unique<YoshiTongue>(g);
    t->yoshi = this;
    YoshiTongue* raw = g.spawn(std::move(t));
    raw->depth = depth - 1;
    tongue_ = raw;
    frameRate_ = 0;
    animFrame_ = 2;
    holdFrame = 0;
    currentFrame = 7;
    lastFrame_ = 0;
    w = 14;
    h = 20;
    setBoxProbes();
    defaultLayer = g.level()->defaultLayer;
    layer = defaultLayer;
    currentMode = 0;
    mode = 0;
    dir = -4;
    vit = 0;
    spd = 0;
    slope = 0;
    lr = 1;
    jump = 5;
    modeAi = 0;
    jumpOff = false;
    frame = 9;
    ready_ = true;
}

YoshiTongue* Yoshi::tongue() const
{
    return static_cast<YoshiTongue*>(tongue_.get());
}

void Yoshi::extendTongue(Entity& rider)
{
    if (YoshiTongue* t = tongue()) t->extend(rider);
}

void Yoshi::act()
{
    if (!ready_) return; // ai() is not defined yet
    Game& g = game();
    if (nearCamera()) {
        mode = g.level()->defaultMode + 1;
        if (modeAi == 0) { // waiting: little hops
            if (vit < 10) vit += 2;
            if (jump == 0) {
                slope = 0;
                vit = -4;
            }
            currentFrame = 7;
        } else { // running away after Mario got hit
            if (spd != dir) {
                dir *= -1;
                spd = dir;
            }
            lr = spd <= 0 ? 2 : 1;
            if (vit < 10) vit += 2;
            currentFrame = 3;
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
    } else if (currentFrame == 7 || currentFrame == 3) {
        g.removeProcess(*this);
        if (Entity* t = tongue_.get()) g.removeClip(*t);
        g.removeClip(*this);
    } else {
        currentFrame = 7;
    }
}

void Yoshi::collide()
{
    if (ready_) standardLevelCol();
}

void Yoshi::touch(Entity& obj)
{
    if (!ready_) return;
    if (!overlaps(obj, w / 2, h / 2, 5, 6)) return;
    if (obj.type == 1 && obj.getOnYoshi(*this)) {
        Game& g = game();
        g.sound("yoshi");
        jumpOff = false;
        modeAi = 0;
        spd = 0;
        vit = 0;
        step();
        moveX = 0;
        moveY = 0;
        g.removeProcess(*this);
    }
}

bool Yoshi::die(int dieType)
{
    if (dieType > 2 && dieType != 5) {
        game().effect("Explode", x + 10 + moveX - 30, y + 10 + moveY - 17); // no sound
        vanish();                                                       // the tongue clip stays
    }
    return false;
}

void Yoshi::step()
{
    if (!ready_) return;
    x += moveX;
    y += moveY;
    if (YoshiTongue* t = tongue()) t->follow();
    animate();
    if (currentMode != mode) currentMode = mode;
}

int Yoshi::rideMove(Entity& mario, int frameId)
{
    Game& g = game();
    currentFrame = frameId < 0 ? kUndef : frameId;
    x = mario.x;
    y = mario.y + 14 + mario.h - 34;
    lr = mario.lr;
    if (YoshiTongue* t = tongue()) t->follow();
    if (jumpOff) {
        mario.mode += -5;
        g.state.marioSuit += -5;
        mario.slope = 0;
        mario.slide = 0;
        spd = 0;
        if (modeAi == 1) spd = lr != 1 ? -4 : 4;
        mario.vit = mario.mode <= 25 ? -18 : -6;
        jump = mario.jump;
        layer = mario.layer;
        slope = mario.slope;
        currentFrame = 7;
        mario.yoshi = nullptr;
        mario.jump = 20;
        g.pushProcess(*this);
    }
    animate();
    return frame - holdFrame;
}

void Yoshi::animate()
{
    static constexpr std::array<int, 13> kFrameStart{0, 0, 2, 3, 6, 7, 8, 9, 10, 11, 12, 13, 10};
    static constexpr std::array<int, 14> kNextFrame{0, 0, 0, 1, 1, -2, 0, 0, 0, 0, 0, 0, 0, 0};
    if (!(currentFrame == lastFrame_)) { // NaN never equals
        frameRate_ = 0;
        animFrame_ = at(kFrameStart, currentFrame);
        next_ = 0;
    }
    frameRate_ += 1;
    animFrame_ += next_ * std::trunc(frameRate_);
    next_ = at(kNextFrame, animFrame_);
    frameRate_ -= std::trunc(frameRate_ / 1) * 1;
    lastFrame_ = currentFrame;
    const double f = animFrame_ + lr * 12 - 12 + holdFrame;
    if (std::isfinite(f)) frame = static_cast<int>(f); // gotoAndStop(NaN) keeps the frame
}

// ---------------------------------------------------------------------------
// tongue
// ---------------------------------------------------------------------------

namespace {
constexpr std::array<int, 8> kTongueActionFrame{0, 0, 8, 8, 9, 10, 11, 12};
constexpr std::array<int, 16> kTongueX{0, 0, 29, 29, 22, 22, 29, 29, 0, 0, -15, -15, -8, -8, -15, -15};
constexpr std::array<int, 16> kTongueY{0, 0, 4, 4, -10, -10, 4, 4, 0, 0, 4, 4, -10, -10, 4, 4};
constexpr std::array<int, 18> kTongueColX{0, 0, 0, 0, 10, 15, 25, 30, 40, 40, 0, -10, -20, -25, -35, -40, -50, -50};
} // namespace

void YoshiTongue::init()
{
    setClip("tongue");
    frame = 2;
    out_ = 0;
    animFrame_ = 0;
    dir = 1;
    lr = 1;
    h = 8;
    w = 10;
    holdingDelay = 0;
    holdingType = 0;
    holdingId = 0;
    holding = nullptr;
    timer = 0;
    delay_ = 0;
}

void YoshiTongue::extend(Entity& rider)
{
    if (out_ != 0 || holdingType == 1) return;
    Game& g = game();
    if (holdingType == 0) {
        out_ = 1;
        animFrame_ = 0;
        dir = 1;
        g.sound("ytongue");
        g.pushProcess(*this);
    } else { // spit out what is held
        out_ = 2;
        animFrame_ = 6;
    }
    lr = rider.lr;
    rider_ = &rider;
}

void YoshiTongue::act()
{
    Game& g = game();
    auto* yo = static_cast<Yoshi*>(yoshi.get());
    if (timer == 0) {
        animFrame_ += asInt(dir);
        if (animFrame_ == 7) {
            dir *= -1;
        } else if (animFrame_ == 0) {
            out_ = 0;
            if (Entity* held = holding.get()) {
                timer = holdingDelay;
                delay_ = 0;
                if (holdingType == 4) {
                    holdingType = 1;
                    if (g.cam.obj) held->powerUp(*g.cam.obj);
                }
                g.removeClip(*held);
                if (yo) yo->holdFrame = 24;
            } else {
                g.removeProcess(*this);
            }
            frame = 2;
        }
    } else if (out_ == 2) {
        if (animFrame_-- == 0) {
            timer = 0;
            out_ = 0;
            holding = nullptr;
            holdingDelay = 0;
            holdingType = 0;
            if (yo) yo->holdFrame = 0;
            g.removeProcess(*this);
            frame = 2;
        }
    } else if (--timer < 96) {
        if (holdingType > 2 && delay_-- == 0 && yo) { // about to swallow: blink the full mouth
            if (yo->holdFrame == 24) {
                yo->holdFrame = 0;
                delay_ = 4;
            } else {
                yo->holdFrame = 24;
                delay_ = 12;
            }
        }
        if (timer == 0) {
            g.sound("yoshi_swallow");
            holding = nullptr;
            holdingDelay = 0;
            holdingType = 0;
            if (yo) yo->holdFrame = 0;
            g.removeProcess(*this);
        }
    }
}

void YoshiTongue::touch(Entity& obj)
{
    const double cx = (frame >= 0 && frame < 18) ? kTongueColX[frame] : kUndef;
    const double dx = x + cx + w / 2 - (obj.x + obj.moveX + obj.w / 2);
    const double rx = w / 2 + obj.w / 2;
    if (!(dx * dx < rx * rx)) return;
    const double dy = y + h / 2 - (obj.y + obj.moveY + obj.h / 2);
    const double ry = h / 2 + obj.h / 2;
    if (!(dy * dy < ry * ry)) return;
    // holding == null: also true once the eaten clip is gone
    if (!holding && animFrame_ > 1 && obj.eated(*this)) {
        if (dir > 0) { // caught on the way out: pull back from here
            animFrame_ -= asInt(dir);
            dir *= -1;
        }
    }
}

void YoshiTongue::follow()
{
    auto* yo = static_cast<Yoshi*>(yoshi.get());
    if (!yo) return;
    if (out_ == 1) {
        frame = animFrame_ + 2 + lr * 8 - 8;
        if (Entity* r = rider_.get()) r->lr = lr;
        yo->lr = lr;
        double f = yo->currentFrame;
        yo->currentFrame = at(kTongueActionFrame, f);
        f += lr * 8 - 8;
        const double tx = at(kTongueX, f);
        const double ty = at(kTongueY, f);
        if (std::isfinite(tx)) x = yo->x + tx; // _x = NaN is ignored
        if (std::isfinite(ty)) y = yo->y + ty;
        if (Entity* held = holding.get()) {
            const double cx = (frame >= 0 && frame < 18) ? kTongueColX[frame] : kUndef;
            const double hx = x + 4 + cx - held->w / 2;
            const double hy = y + 5 - held->h / 2;
            if (std::isfinite(hx)) held->x = hx;
            if (std::isfinite(hy)) held->y = hy;
        }
    } else if (out_ == 2) {
        double f = yo->currentFrame;
        yo->currentFrame = at(kTongueActionFrame, f);
        f += lr * 8 - 8;
        if (animFrame_ == 3) blow(std::isfinite(f) ? static_cast<int>(f) : -1);
    }
}

void YoshiTongue::blow(int f)
{
    static constexpr std::array<int, 16> kDx{0, 0, 22, 22, 22, 22, 22, 22, 0, 0, -28, -28, -28, -28, -28, -28};
    static constexpr std::array<int, 16> kDy{0, 0, -20, -20, -20, -20, -16, -16, 0, 0, -20, -20, -20, -20, -16, -16};
    Game& g = game();
    const Entity* yo = yoshi.get();
    const bool known = f >= 0 && f < 16;
    const double bx = (yo ? yo->x : kUndef) + (known ? kDx[f] : kUndef);
    const double by = (yo ? yo->y : kUndef) + (known ? kDy[f] : kUndef);
    if (holdingType < 4) {
        g.sound("yoshi_spill");
        if (Actor* a = attachObject(holdingId, bx, by)) {
            a->dir = lr != 1 ? -8 : 8;
            a->generated = true;
        }
    } else if (holdingType == 5) {
        g.sound("yoshi_fire");
        const std::array<double, 3> vits{0, -2, 2};
        for (double v : vits) {
            auto b = std::make_unique<YoshiFireball>(g);
            b->x = bx;
            b->y = by;
            b->spd = lr != 1 ? -5 : 5;
            b->vit = v;
            g.spawn(std::move(b))->depth = g.nextHighestDepth();
        }
    }
}

std::unique_ptr<Actor> makeYoshi(Game& game, int graph)
{
    switch (graph) {
    case 300: return std::make_unique<Yoshi>(game);
    case 333: return std::make_unique<YoshiEgg>(game);
    default: return nullptr;
    }
}

} // namespace smf2
