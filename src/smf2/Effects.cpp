#include "Effects.h"

#include "Core.h"
#include "Game.h"

namespace smf2 {

namespace {
std::string_view linkage(EffectClip::Kind k)
{
    switch (k) {
    case EffectClip::Kind::HitStar: return "Hit_star";
    case EffectClip::Kind::Explode: return "Explode";
    case EffectClip::Kind::Explode2: return "Explode2";
    case EffectClip::Kind::Explode3: return "explode3";
    case EffectClip::Kind::Splash: return "Splash";
    case EffectClip::Kind::ComboPoint: return "Combo_point";
    }
    return "";
}
} // namespace

JumpSustain::JumpSustain(Game& game) : Actor{game}
{
    setClip("Jump_sus");
    w = kUndef;
    h = kUndef;
}

void JumpSustain::init()
{
    game().pushProcess(*this);
    timer = 0;
}

void JumpSustain::step()
{
    Game& g = game();
    Entity* m = g.cam.obj;
    if (m && ++timer < 8 && m->currentMode < 25 && g.input().up && m->vit <= -14) {
        if (timer == 2) g.sound("spring");
        if (m->vit == -14) m->vit = -16;
    } else {
        vanish();
    }
}

std::unique_ptr<Actor> makeEffect(Game& game, std::string_view name)
{
    using K = EffectClip::Kind;
    if (name == "Jump_sus") return std::make_unique<JumpSustain>(game);
    if (name == "Hit_star") return std::make_unique<EffectClip>(game, K::HitStar);
    if (name == "Explode") return std::make_unique<EffectClip>(game, K::Explode);
    if (name == "Explode2") return std::make_unique<EffectClip>(game, K::Explode2);
    if (name == "explode3") return std::make_unique<EffectClip>(game, K::Explode3);
    if (name == "Splash") return std::make_unique<EffectClip>(game, K::Splash);
    if (name == "Combo_point") return std::make_unique<EffectClip>(game, K::ComboPoint);
    return nullptr;
}

EffectClip::EffectClip(Game& game, Kind kind) : Actor{game}, kind_{kind}
{
    setClip(linkage(kind));
    // No w/h/_type: other objects' overlap tests against it are NaN, i.e. false.
    w = kUndef;
    h = kUndef;
}

void EffectClip::init()
{
    game().pushProcess(*this);
    switch (kind_) {
    case Kind::HitStar:
        timer_ = 6;
        counter_ = 0;
        frame = 1;
        break;
    case Kind::Explode:
    case Kind::Explode2:
        counter_ = 1;
        frame = 2;
        break;
    case Kind::Splash:
        counter_ = 2;
        break;
    case Kind::Explode3:
        vit = -10;
        height_ = 20; // two rows of two 10px pieces
        break;
    case Kind::ComboPoint:
        frame = points != 0 ? 1 : 2;
        height_ = y - 30; // heigth
        break;
    }
}

void EffectClip::act()
{
    Game& g = game();
    switch (kind_) {
    case Kind::HitStar:
        if (--timer_ > 0) {
            counter_ = (counter_ + 1) % 4;
            frame = counter_ / 2 + 2;
        } else {
            vanish();
        }
        break;
    case Kind::Explode:
    case Kind::Explode2:
    case Kind::Splash: {
        const int last = kind_ == Kind::Explode ? 16 : kind_ == Kind::Explode2 ? 6 : 12;
        if (++counter_ < last) frame = counter_;
        else vanish();
        break;
    }
    case Kind::Explode3:
        // p1/p2 rise 4 and p3/p4 sink 4 per frame, so the clip grows 8.
        spread += 4;
        height_ += 8;
        if (vit < 14) vit += 2;
        y += vit;
        if (y - height_ / 2 > -g.cam.camY + 260) vanish();
        break;
    case Kind::ComboPoint:
        if (y > height_) {
            y -= 2;
        } else {
            if (combo == g.state.combo) g.state.combo = 0;
            vanish();
        }
        break;
    }
}

} // namespace smf2
