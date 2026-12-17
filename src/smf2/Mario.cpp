// Ports of every Mario form clip (DefineSprite_*_Mario_<n>):
//   MarioGround  1-4, 16-19 (carrying), 26-29 and 41-44 (under water)
//   MarioFlight  5 (cape flight)
//   MarioYoshi   6-9, 31-34
//   MarioClimb   11-14, 36-39
//   MarioWall    51-54
//   MarioTransition 10, MarioDead 0, and Mario_invincible.
#include "Mario.h"

#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "TileTables.h"
#include "Yoshi.h"

#include <algorithm>
#include <array>
#include <format>

namespace smf2 {

namespace {

// action_frame of Mario_16/17/18 (the carrying forms).
constexpr std::array<int, 120> kCarryActionFrame = {
    0,  2,  2,  2,  2,  2,  2,  2,  2,  2,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,
    4,  4,  4,  4,  4,  4,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,
    6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12,
    12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 0,  2,  2,  2,  2,  2,
    2,  2,  2,  2,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,
};
// action_frame of Mario_6..9 (riding Yoshi): Yoshi's animation for the state
constexpr std::array<int, 120> kRideActionFrame = {2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14};
// action_frame of Mario_26/27/29 (swimming)
constexpr std::array<int, 120> kWaterActionFrame = {0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4};
// action_frame of Mario_28 (swimming, fire)
constexpr std::array<int, 150> kWaterFireActionFrame = {0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12};
// action_frame of Mario_cape_2 (the cape clip of Mario_29/44)
constexpr std::array<int, 120> kCape2Frame = {1, 5, 5, 5, 3, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 1, 5, 5, 5, 3, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5};
// holding_x / holding_y of Mario_16
constexpr std::array<int, 10> kHoldingX = {0, 0, 11, -17, 11, -17, 11, -17, 11, -17};
constexpr std::array<int, 10> kHoldingY = {0, 0, -1, -1, -1, -1, -1, -1, -11, -11};
// action_frame of Mario_4 (cape)
constexpr std::array<int, 120> kCapeActionFrame = {0, 2, 2, 2, 4, 2, 6, 6, 6, 6, 8, 8, 8, 8, 8, 8, 10, 10, 10, 10, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18};
// action_frame of Mario_19 (cape, carrying)
constexpr std::array<int, 120> kCapeCarryActionFrame = {0, 2, 2, 2, 2, 2, 4, 4, 4, 4, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 0, 2, 2, 2, 2, 2, 4, 4, 4, 4, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6};
// action_frame of Mario_cape_1 (the cape clip of Mario_4/19)
constexpr std::array<int, 120> kCape1Frame = {1, 5, 5, 5, 3, 5, 5, 5, 5, 5, 1, 1, 1, 1, 1, 1, 5, 5, 5, 5, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 1, 5, 5, 5, 3, 5, 5, 5, 5, 5, 1, 1, 1, 1, 1, 1, 5, 5, 5, 5, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7};
// holding_x of Mario_17
constexpr std::array<int, 10> kHoldingXBig = {0, 0, 10, -16, 10, -16, 10, -16, 10, -16};
// holding_y of Mario_17
constexpr std::array<int, 10> kHoldingYBig = {0, 0, 10, 10, 10, 10, 10, 10, -1, -1};
// holding_x of Mario_19
constexpr std::array<int, 12> kHoldingXCape = {0, 0, 10, -16, 10, -16, 10, -16, 10, -16, 10, -16};
// holding_y of Mario_19
constexpr std::array<int, 12> kHoldingYCape = {0, 0, 10, 10, 10, 10, 10, 10, 10, 10, -1, -1};

// Mario_3's action_frame: Mario_1's plus the fireball throw (action 120).
int fireActionFrame(int i)
{
    if (i >= 0 && i < static_cast<int>(kMario1ActionFrame.size())) return kMario1ActionFrame[static_cast<size_t>(i)];
    if (i >= 120 && i < 130) return 16;
    if (i >= 130 && i < 150) return 18;
    return -1; // undefined
}

} // namespace

// ---------------------------------------------------------------------------
// Shared
// ---------------------------------------------------------------------------

void MarioBase::copyFrom(const MarioBase& o)
{
    x = o.x;
    y = o.y;
    h = o.h;
    w = o.w;
    vit = o.vit;
    spd = o.spd;
    moveX = o.moveX;
    moveY = o.moveY;
    action = o.action;
    lr = o.lr;
    crouch = o.crouch;
    jump = o.jump;
    holding = o.holding;
    invincible = o.invincible;
    yoshi = o.yoshi;
    type = o.type;
    slide = o.slide;
    slope = o.slope;
    layer = o.layer;
    depthHint = o.depth;
}

MarioBase* MarioBase::replaceWithForm(int modeId)
{
    Game& g = game();
    auto next = makeMarioForm(g, modeId);
    next->copyFrom(*this);
    MarioBase* raw = g.spawn(std::move(next));
    g.removeProcess(*this);
    g.removeClip(*this);
    g.cam.obj = raw; // after removeClip(), which forgets the camera
    return raw;
}

void MarioBase::landLevelCol(bool setAction, bool clampTop)
{
    Game& g = game();
    for (size_t i = 0; i < g.platforms().size(); ++i) {
        if (Entity* p = g.platforms()[i]->entity(); p && p->alive()) p->platformCol(*this);
    }
    if (!alive()) return;

    // Keep Mario on screen; being pushed off it by an auto-scroller kills him.
    const Camera& cam = g.cam;
    double d = x + moveX + 7 - (-(cam.camX + cam.autoSpd) + 160);
    if (d * d > 19600) {
        moveX -= d >= 0 ? d - 140 : 140 + d;
        spd += -cam.autoSpd - spd;
        if (setAction) action = cam.autoSpd <= 0 ? 1 : 2;
        d = x + 7 - (-cam.camX + 160);
        if (d * d > 19600) die(4);
    }
    if (y > -cam.camY + 260) die(4); // fell out of the level
    if (clampTop && y + moveY < -(cam.camY + cam.autoVit)) {
        vit = 0;
        moveY = -(cam.camY + cam.autoVit) - y;
    }

    Layer* previous = layer;
    layer = defaultLayer;
    checkCol(previous ? previous->other : nullptr);
    checkCol(previous);
    if (layer != previous) checkCol(layer);
}

std::unique_ptr<MarioBase> makeMarioForm(Game& game, int modeId)
{
    switch (modeId) {
    case 0: return std::make_unique<MarioDead>(game);
    case 1: return std::make_unique<MarioGround>(game, 1, false);
    case 2: return std::make_unique<MarioGround>(game, 2, false);
    case 3: return std::make_unique<MarioGround>(game, 3, false);
    case 4: return std::make_unique<MarioGround>(game, 4, false);
    case 5: return std::make_unique<MarioFlight>(game);
    case 6: return std::make_unique<MarioYoshi>(game, 1);
    case 7: return std::make_unique<MarioYoshi>(game, 2);
    case 8: return std::make_unique<MarioYoshi>(game, 3);
    case 9: return std::make_unique<MarioYoshi>(game, 4);
    case 31: return std::make_unique<MarioYoshi>(game, 1, true);
    case 32: return std::make_unique<MarioYoshi>(game, 2, true);
    case 33: return std::make_unique<MarioYoshi>(game, 3, true);
    case 34: return std::make_unique<MarioYoshi>(game, 4, true);
    case 10: return std::make_unique<MarioTransition>(game);
    case 11: return std::make_unique<MarioClimb>(game, 1);
    case 12: return std::make_unique<MarioClimb>(game, 2);
    case 13: return std::make_unique<MarioClimb>(game, 3);
    case 14: return std::make_unique<MarioClimb>(game, 4);
    case 51: return std::make_unique<MarioWall>(game, 1);
    case 52: return std::make_unique<MarioWall>(game, 2);
    case 53: return std::make_unique<MarioWall>(game, 3);
    case 54: return std::make_unique<MarioWall>(game, 4);
    case 36: return std::make_unique<MarioClimb>(game, 1, true);
    case 37: return std::make_unique<MarioClimb>(game, 2, true);
    case 38: return std::make_unique<MarioClimb>(game, 3, true);
    case 39: return std::make_unique<MarioClimb>(game, 4, true);
    case 16: return std::make_unique<MarioGround>(game, 1, true);
    case 17: return std::make_unique<MarioGround>(game, 2, true);
    case 18: return std::make_unique<MarioGround>(game, 3, true);
    case 19: return std::make_unique<MarioGround>(game, 4, true);
    case 26: return std::make_unique<MarioGround>(game, 1, false, true);
    case 27: return std::make_unique<MarioGround>(game, 2, false, true);
    case 28: return std::make_unique<MarioGround>(game, 3, false, true);
    case 29: return std::make_unique<MarioGround>(game, 4, false, true);
    case 41: return std::make_unique<MarioGround>(game, 1, true, true);
    case 42: return std::make_unique<MarioGround>(game, 2, true, true);
    case 43: return std::make_unique<MarioGround>(game, 3, true, true);
    case 44: return std::make_unique<MarioGround>(game, 4, true, true);
    default: {
        game.emit({EventKind::UnsupportedForm, std::format("Mario_{}", modeId), modeId});
        // The nearest ported form: same carrying state, suit clamped to 1..4.
        const int base = ((modeId % 5) + 4) % 5 + 1; // 1..5
        const int suit = std::clamp(base == 5 ? 2 : base, 1, 4);
        const bool carrying = (modeId % 25) >= 16 && (modeId % 25) <= 19;
        return std::make_unique<MarioGround>(game, suit, carrying, modeId > 25 && modeId < 50);
    }
    }
}

// ---------------------------------------------------------------------------
// Mario_1..4, Mario_16..19, Mario_26..29, Mario_41..44
// ---------------------------------------------------------------------------

MarioGround::MarioGround(Game& game, int suit, bool carrying, bool water)
    : MarioBase{game}, suit_{suit}, carrying_{carrying}, water_{water}
{
}

std::string_view MarioGround::clipName() const
{
    using Suits = std::array<std::string_view, 4>;
    static constexpr std::array<std::array<Suits, 2>, 2> kNames{{
        {{{"Mario_1", "Mario_2", "Mario_3", "Mario_4"}, {"Mario_16", "Mario_17", "Mario_18", "Mario_19"}}},
        {{{"Mario_26", "Mario_27", "Mario_28", "Mario_29"}, {"Mario_41", "Mario_42", "Mario_43", "Mario_44"}}}}};
    return kNames[water_ ? 1 : 0][carrying_ ? 1 : 0][suit_ - 1];
}

bool MarioGround::holdOffset(int f, double& dx, double& dy) const
{
    auto pick = [&](const auto& xs, const auto& ys) {
        if (f < 0 || f >= static_cast<int>(xs.size())) return false; // undefined: _x = NaN is ignored
        dx = xs[static_cast<size_t>(f)];
        dy = ys[static_cast<size_t>(f)];
        return true;
    };
    if (suit_ == 1) return pick(kHoldingX, kHoldingY);
    if (suit_ == 4 && !water_) return pick(kHoldingXCape, kHoldingYCape); // Mario_44 uses Mario_42's
    return pick(kHoldingXBig, kHoldingYBig);
}

void MarioGround::moveCape(int frameId)
{
    Entity* c = cape_.get();
    if (!c) return;
    c->x = x;
    c->y = y - (34 - h);
    const auto& table = water_ ? kCape2Frame : kCape1Frame;
    if (frameId >= 0 && frameId < static_cast<int>(table.size())) c->frame = table[static_cast<size_t>(frameId)] + lr;
}

void MarioGround::init()
{
    Game& g = game();
    if (depthHint != 0) depth = depthHint;
    g.pushProcess(*this);
    if (carrying_) {
        if (Entity* held = holding.get()) held->carrier = this;
    }
    updateFrame();
    const double small = standH() - crouchDelta();
    if (crouch == 30) {
        y -= small - h;
        h = small;
    } else {
        y -= standH() - h;
        h = standH();
    }
    if (suit_ == 4) {
        // Mario_cape_1 (Mario_cape_2 under water), just below Mario; it follows him in update().
        Prop* c = g.spawn(std::make_unique<Prop>(g, water_ ? "Mario_cape_2" : "Mario_cape_1"));
        c->depth = depth - 1;
        cape_ = c;
        const int s = asInt(spd) + 10;
        const int sf = s >= 0 && s < static_cast<int>(kMario1SpdFrame.size()) ? kMario1SpdFrame[static_cast<size_t>(s)] : 0;
        moveCape(sf + jump + action + crouch + slide);
        flySpeed_ = 20;
        fly_ = false;
    }
    w = 14;
    setBoxProbes();
    currentMode = (water_ ? 25 : 0) + (carrying_ ? 15 : 0) + suit_;
    defaultLayer = g.level()->defaultLayer;
    if (carrying_) {
        if (Entity* held = holding.get()) held->heldMove(frame);
    }
    if (water_) {
        maxSpd_ = 4;
        keyHold_ = 0;
        if (vit > 4) vit = 4;
        else if (vit < -6) vit = -6;
    }
}

void MarioGround::act()
{
    Game& g = game();
    const Input& in = g.input();
    double target = 0;
    const double value = 1;

    action = 0;
    mode = g.level()->defaultMode + g.state.marioSuit;

    const bool cape = suit_ == 4;
    const double top = water_ ? maxSpd_ : 6;
    // Running at full speed with X held charges the take-off (cape on land, not carrying).
    auto runUp = [&](double full) {
        if (!cape || carrying_ || water_) return;
        if (in.carry) {
            if (spd == full && --flySpeed_ <= 0) action = 6;
        } else {
            flySpeed_ = 20;
        }
    };
    if (in.right) {
        slide = 0;
        lr = 1;
        target = top;
        action = 1;
        runUp(6);
    } else if (in.left) {
        slide = 0;
        lr = 2;
        target = -top;
        action = 2;
        runUp(-6);
    }

    if (water_) {
        // A stroke: up pushes Mario upwards (not while crouching).
        if (in.up) {
            if (crouch == 0) {
                if (jump == 0) {
                    slide = 0;
                    slope = 0;
                    jump = 10;
                }
                vit = -6;
                if (keyHold_ == 0) { // (the swim animation clip restarts here)
                    keyHold_ = 1;
                    g.sound("swim");
                }
            }
        } else {
            keyHold_ = 0;
        }
    } else if (!cape) {
        if (in.up && jump == 0) {
            g.sound("jump");
            slide = 0;
            slope = 0;
            jump = 6;
            vit = -20;
        }
    } else if (jump == 0) {
        if (in.up) {
            g.sound("jump");
            vit = -20;
            slide = 0;
            slope = 0;
            jump = 5;
            if (flySpeed_ <= 0) {
                fly_ = true;
                height_ = 460;
            }
        }
    } else {
        // Mario_4 hands over to Mario_5 (Mode = 5); Mario_19 just stops climbing.
        if (in.up) {
            if (fly_) {
                if ((height_ -= 12) > 0) {
                    action = 6;
                    vit = -12;
                } else if (carrying_) {
                    fly_ = false;
                } else {
                    mode = 5;
                }
            } else if (vit > 4) {
                vit = 4; // glide
            }
        } else if (fly_) {
            if (carrying_) fly_ = false;
            else mode = 5;
        }
        flySpeed_ = 20;
    }

    const double dh = crouchDelta();
    if (in.down) {
        if (jump == 0) {
            if (carrying_) {
                if (crouch == 0) {
                    h = standH() - dh;
                    y += dh;
                    crouch = 30;
                }
                target = 0;
            } else if (slide == 0) {
                if (slope == 0) {
                    if (crouch == 0) {
                        h = standH() - dh;
                        y += dh;
                        crouch = 30;
                    }
                    target = 0;
                } else {
                    if (crouch == 30) {
                        crouch = 0;
                        y -= dh;
                        h = standH();
                    }
                    if (action == 0) {
                        slide = 60;
                        target = 0;
                    }
                }
            }
        }
    } else if (crouch > 0 && jump == 0) {
        crouch = 0;
        y -= dh;
        h = standH();
    }

    if (!carrying_ && slide > 0) {
        if (jump == 0) {
            target = water_ ? asInt(slope / 3.0) : slope;
            if (slope == 0 && asInt(spd) == 0) slide = 0;
        } else {
            spd = target = asInt(spd);
        }
    }

    // The Space key: small Mario releases the reserve item, fire Mario throws.
    if (suit_ == 1 && !carrying_) {
        if (in.reserve) g.addReserve(0);
    } else if (suit_ == 3 && !carrying_) {
        if (in.reserve) {
            if (keyOff_ == 0 && crouch == 0 && slide == 0 && g.fireballs < 2) {
                g.sound("fire_ball");
                using Offsets = std::array<std::array<double, 3>, 2>;
                static constexpr Offsets kOffset{{{12, 14, 8}, {12, -10, -8}}};
                static constexpr Offsets kWaterOffset{{{14, 14, 8}, {14, -10, -8}}};
                const auto& o = (water_ ? kWaterOffset : kOffset)[lr == 2 ? 1 : 0];
                auto ball = std::make_unique<Fireball>(g);
                ball->y = y + o[0];
                ball->x = x + o[1];
                ball->dir = o[2];
                g.spawn(std::move(ball));
                action = 120;
                ++g.fireballs;
                keyOff_ = 1;
            }
        } else {
            keyOff_ = 0;
        }
    }
    if (cape && water_ && !carrying_ && in.carry) action = 90; // Mario_29

    if (spd > target) {
        if (cape && !water_) flySpeed_ = 20;
        spd -= value;
    } else if (spd < target) {
        if (cape && !water_) flySpeed_ = 20;
        spd += value;
    }

    // Airborne unless a floor handler sets jump back to 0 during collision.
    // Holding up therefore re-jumps on the first grounded frame.
    jump = 20;
    if (water_) {
        if (vit < 0) {
            vit += 1;
            jump = 10;
        } else if (vit < 4) {
            vit += 1;
        }
        maxSpd_ = 4; // hit_floor() lowers it again while on the floor
    } else if (vit < 0) {
        vit += 2;
        jump = 10;
    } else if (vit < 10) {
        vit += 2;
    }

    moveX = asInt(spd) + (layer ? layer->spd : 0);
    moveY = vit + (layer ? layer->vit : 0);
}

void MarioGround::collide()
{
    landLevelCol(!(suit_ == 4 && !carrying_ && fly_), water_);
}

void MarioGround::checkCol(Layer* L)
{
    if (suit_ == 1) probeBox(L);
    else probeBoxTall(L);
}

void MarioGround::step()
{
    x += moveX;
    y += moveY;
    updateFrame();
    if (carrying_) {
        if (Entity* held = holding.get()) held->heldMove(frame);
    }
    if (currentMode != mode) changeMode(mode);
}

void MarioGround::updateFrame()
{
    const int s = asInt(spd) + 10;
    const int sf = s >= 0 && s < static_cast<int>(kMario1SpdFrame.size()) ? kMario1SpdFrame[static_cast<size_t>(s)] : 0;
    // Mario_26/27/28 leave spd_frame out of the sum.
    const bool noSpd = water_ && !carrying_ && suit_ != 4;
    const int a = (noSpd ? 0 : sf) + jump + action + crouch + slide;
    moveCape(a);
    int base = -1;
    auto lookup = [a](const auto& table) { return a >= 0 && a < static_cast<int>(table.size()) ? table[static_cast<size_t>(a)] : -1; };
    if (water_) {
        if (carrying_) base = lookup(kCarryActionFrame);
        else if (suit_ == 3) base = lookup(kWaterFireActionFrame);
        else base = lookup(kWaterActionFrame);
    } else if (suit_ == 4) {
        base = lookup(carrying_ ? kCapeCarryActionFrame : kCapeActionFrame);
    } else if (carrying_) {
        if (a >= 0 && a < static_cast<int>(kCarryActionFrame.size())) base = kCarryActionFrame[static_cast<size_t>(a)];
    } else if (suit_ == 3) {
        base = fireActionFrame(a);
    } else if (a >= 0 && a < static_cast<int>(kMario1ActionFrame.size())) {
        base = kMario1ActionFrame[static_cast<size_t>(a)];
    }
    if (base >= 0) frame = base + lr + 1; // gotoAndStop(NaN) keeps the frame
}

void MarioGround::hitRoof()
{
    if (water_) {
        if (keyHold_ < 2) {
            keyHold_ = 2;
            game().sound("top_hit");
        }
        return;
    }
    game().sound("top_hit");
    if (suit_ == 4 && fly_) {
        if (carrying_) fly_ = false;
        else mode = 5;
    }
}

void MarioGround::hitFloor()
{
    if (water_) maxSpd_ = 2;
}

void MarioBase::leaveWater(int px)
{
    Game& g = game();
    Layer* L = layerId;
    if (!L) return;
    const int row = asInt((y + moveY - L->posY - L->vit) / kTileSize);
    const double surface = row * kTileSize + kTileSize + L->posY + L->vit;
    if (L->mapAt(row, px) == kColWater) {
        mode += 25;
    } else if (y >= surface - L->vit) {
        vit = 0;
        moveY = surface - y;
        if (y == surface - L->vit && g.input().up) { // jump out
            vit = -20;
            g.effect("Splash", x + w / 2 - 10 - (L->posX + L->spd), y - 12 - (L->posY + L->vit), 0, L); // on Layer_id
        } else {
            mode += 25;
        }
    }
}

void MarioGround::getOutOfWater(int px, int)
{
    if (water_ && jump != 0) leaveWater(px);
}

bool MarioGround::die(int dieType)
{
    Game& g = game();
    if (suit_ == 1) {
        if (dieType < 5) {
            if (invincible == 0 || dieType > 1) {
                currentMode = 0; // update() then switches to Mario_0
                g.stopGameplay();
                if (dieType == 3) {
                    moveX = 0;
                    moveY = 0;
                }
            }
        } else {
            vit = water_ ? -6 : -10; // bounced by a block hit from below
        }
        return invincible != 0;
    }
    if (dieType < 4) {
        if ((invincible == 0 || dieType > 1) && g.state.marioSuit != 1) {
            mode -= suit_ - 1; // big -> small, fire -> small
            g.state.marioSuit = 1;
            g.sound("enter_pipe");
            if (dieType == 3) {
                moveX = 0;
                moveY = 0;
            }
            if (invincible == 0) {
                invincible = 1;
                g.inv = g.spawn(std::make_unique<MarioInvincible>(g));
            }
        }
    } else if (dieType != 5) {
        currentMode = 0;
        g.stopGameplay();
    } else {
        vit = water_ ? -6 : -10;
    }
    return invincible != 0;
}

void MarioGround::changeMode(int modeId)
{
    const int next = currentMode != 0 ? modeId : 0;
    replaceWithForm(next);
    if (Entity* c = cape_.get()) game().removeClip(*c); // Cape.removeMovieClip()
}

bool MarioGround::getOnYoshi(Entity& obj)
{
    if (carrying_) return false;
    if (!holding && !yoshi && vit >= 0 && jump != 0 && y + h <= obj.y + 4) {
        yoshi = &obj;
        mode += 5;
        lr = obj.lr;
        vit = 4;
        jump = obj.jump;
        slope = obj.slope;
        layer = obj.layer;
        game().state.marioSuit += 5;
        return true;
    }
    return false;
}

bool MarioGround::getObject()
{
    if (carrying_) return false;
    if (game().input().carry && !holding && !yoshi && slide == 0) {
        const int m = asInt(mode / 5.0);
        if (m == 0 || m == 5) {
            mode += 15;
            return true;
        }
    }
    return false;
}

void MarioGround::getOnVines(int px, int py)
{
    const Input& in = game().input();
    if (water_) {
        // Swimming: a stroke (vit -5 after the first frame's +1) is cancelled
        // on a vine. Mario_41 has no handler, Mario_42..44 skip the map test.
        if (carrying_ && suit_ == 1) return;
        if (in.up && !in.carry) {
            if (vit == -5) {
                bool vine = true;
                if (!carrying_) {
                    py = asInt((y - layerId->posY - layerId->vit) / kTileSize);
                    px = asInt((x + 7 + moveX - layerId->posX - layerId->spd) / kTileSize);
                    vine = layerId->mapAt(py, px) == kColVine;
                }
                if (vine) {
                    moveY -= vit;
                    vit = 0;
                }
            }
            mode += 10;
            layer = layerId;
        }
        return;
    }
    if (carrying_) return;
    if (in.up && !in.carry) {
        if (vit == -18) {
            // Grabbed on the first frame of a jump: cancel the jump.
            py = asInt((y - layerId->posY - layerId->vit) / kTileSize);
            px = asInt((x + 7 + moveX - layerId->posX - layerId->spd) / kTileSize);
            const bool vine = layerId->mapAt(py, px) == kColVine || (suit_ == 1 && layerId->mapAt(py - 1, px) == kColVine);
            if (vine) {
                moveY -= vit;
                vit = 0;
            }
        }
        mode += 10;
        layer = layerId;
    }
}

void MarioGround::getOnWall(double pos, int wallDir)
{
    if (carrying_ || water_) return;
    if (19 - pos >= 7 && (spd == 6 * wallDir || currentMode > 50)) {
        if (mode < 25) mode += 50;
    }
}

// ---------------------------------------------------------------------------
// Mario_6/7/8/9
// ---------------------------------------------------------------------------

std::string_view MarioYoshi::clipName() const
{
    static constexpr std::array<std::array<std::string_view, 4>, 2> kNames{
        {{"Mario_6", "Mario_7", "Mario_8", "Mario_9"}, {"Mario_31", "Mario_32", "Mario_33", "Mario_34"}}};
    return kNames[water_ ? 1 : 0][suit_ - 1];
}

int MarioYoshi::ride()
{
    const int s = asInt(spd) + 10;
    const int sf = s >= 0 && s < static_cast<int>(kMario1SpdFrame.size()) ? kMario1SpdFrame[static_cast<size_t>(s)] : 0;
    const int a = sf + jump + action + crouch + slide;
    const int f = a >= 0 && a < static_cast<int>(kRideActionFrame.size()) ? kRideActionFrame[static_cast<size_t>(a)] : -1;
    if (Entity* yo = yoshi.get()) frame = yo->rideMove(*this, f); // no Yoshi: gotoAndStop(undefined)
    return a;
}

void MarioYoshi::init()
{
    Game& g = game();
    if (depthHint != 0) depth = depthHint;
    g.pushProcess(*this);
    const Entity* yo = yoshi.get();
    const double yoshiY = yo ? yo->y : kUndef;
    if (crouch == 30) {
        y = yoshiY - (suit_ == 1 ? 0 : 8);
        h = crouchH();
    } else {
        y = yoshiY - (suit_ == 1 ? 14 : 18);
        h = standH();
    }
    x = yo ? yo->x : kUndef;
    w = 14;
    setBoxProbes();
    const int a = ride();
    if (suit_ == 4) {
        Prop* c = g.spawn(std::make_unique<Prop>(g, water_ ? "Mario_cape_2" : "Mario_cape_1"));
        c->depth = depth - 1;
        c->x = x;
        c->y = y - (34 - h);
        const auto& table = water_ ? kCape2Frame : kCape1Frame;
        if (a >= 0 && a < static_cast<int>(table.size())) c->frame = table[static_cast<size_t>(a)] + lr;
        cape_ = c;
        flySpeed_ = 20;
        fly_ = false;
    }
    currentMode = (water_ ? 30 : 5) + suit_;
    defaultLayer = g.level()->defaultLayer;
    if (water_) {
        maxSpd_ = 4;
        keyHold_ = 0;
        if (vit > 4) vit = 4;
        else if (vit < -6) vit = -6;
    }
}

void MarioYoshi::act()
{
    Game& g = game();
    const Input& in = g.input();
    double target = 0;
    const double value = 1;
    action = 0;
    mode = g.level()->defaultMode + g.state.marioSuit;
    auto* yo = dynamic_cast<Yoshi*>(yoshi.get());
    if (yo) yo->jumpOff = in.carry;

    const double top = water_ ? maxSpd_ : 6;
    if (in.right) {
        slide = 0;
        lr = 1;
        target = top;
        action = 1;
    } else if (in.left) {
        slide = 0;
        lr = 2;
        target = -top;
        action = 2;
    }

    if (water_) {
        if (in.up) {
            if (crouch == 0) {
                if (jump == 0) {
                    slide = 0;
                    slope = 0;
                    jump = 10;
                }
                vit = -6;
                if (keyHold_ == 0) {
                    keyHold_ = 1;
                    g.sound("swim");
                }
            }
        } else {
            keyHold_ = 0;
        }
    } else if (suit_ != 4) {
        if (in.up && jump == 0) {
            g.sound("jump");
            slide = 0;
            slope = 0;
            jump = 20;
            vit = -20;
        }
    } else if (jump == 0) {
        if (in.up) {
            g.sound("jump");
            vit = -20;
            slide = 0;
            slope = 0;
            jump = 5;
            if (flySpeed_ <= 0) {
                fly_ = true;
                height_ = 460;
            }
        }
    } else {
        if (in.up) {
            if (fly_) {
                if ((height_ -= 12) > 0) {
                    action = 6;
                    vit = -12;
                } else {
                    fly_ = false;
                }
            } else if (vit > 4) {
                vit = 4;
            }
        } else if (fly_) {
            fly_ = false;
        }
        flySpeed_ = 20;
    }

    const double dh = standH() - crouchH();
    if (in.down) {
        if (jump == 0 && slide == 0) {
            if (slope == 0) {
                if (crouch == 0) {
                    h = crouchH();
                    y += dh;
                    crouch = 30;
                }
                target = 0;
            } else {
                if (crouch == 30) {
                    crouch = 0;
                    y -= dh;
                    h = standH();
                }
                if (action == 0) {
                    slide = 60;
                    target = 0;
                }
            }
        }
    } else if (crouch > 0 && jump == 0) {
        crouch = 0;
        y -= dh;
        h = standH();
    }

    if (slide > 0) {
        if (jump == 0) {
            target = water_ ? asInt(slope / 3.0) : slope;
            if (slope == 0 && asInt(spd) == 0) slide = 0;
        } else {
            spd = target = asInt(spd);
        }
    }

    if (in.reserve && yo) yo->extendTongue(*this);

    if (spd > target) {
        if (suit_ == 4 && !water_) flySpeed_ = 20;
        spd -= value;
    } else if (spd < target) {
        if (suit_ == 4 && !water_) flySpeed_ = 20;
        spd += value;
    }

    jump = 20;
    if (water_) {
        if (vit < 0) {
            vit += 1;
            jump = 10;
        } else if (vit < 4) {
            vit += 1;
        }
        maxSpd_ = 4;
    } else if (vit < 0) {
        vit += 2;
        jump = 10;
    } else if (vit < 10) {
        vit += 2;
    }
    moveX = asInt(spd) + (layer ? layer->spd : 0);
    moveY = vit + (layer ? layer->vit : 0);
}

void MarioYoshi::step()
{
    x += moveX;
    y += moveY;
    const int a = ride();
    if (Entity* c = cape_.get()) {
        c->x = x;
        c->y = y - (34 - h) - 14;
        const auto& table = water_ ? kCape2Frame : kCape1Frame;
        if (a >= 0 && a < static_cast<int>(table.size())) c->frame = table[static_cast<size_t>(a)] + lr;
    }
    if (currentMode != mode) changeMode(mode);
}

void MarioYoshi::hitRoof()
{
    if (water_) {
        if (keyHold_ >= 2) return;
        keyHold_ = 2;
    }
    game().sound("top_hit");
}

void MarioYoshi::hitFloor()
{
    if (water_) maxSpd_ = 2;
}

void MarioYoshi::getOutOfWater(int px, int)
{
    if (water_ && jump != 0) leaveWater(px);
}

bool MarioYoshi::die(int dieType)
{
    Game& g = game();
    auto knockOff = [&] {
        if (invincible == 0 && g.state.marioSuit > 5) {
            g.sound("Yoshi_hit");
            if (auto* yo = dynamic_cast<Yoshi*>(yoshi.get())) {
                yo->jumpOff = true;
                yo->modeAi = 1;
            }
            invincible = 1;
            g.inv = g.spawn(std::make_unique<MarioInvincible>(g));
        }
    };
    if (suit_ == 1 ? dieType == 1 : dieType < 4) {
        if (dieType == 1) {
            knockOff();
        } else if (g.state.marioSuit != 6) { // squashed (2, 3): shrink, stay on Yoshi
            mode += -1;
            g.state.marioSuit = 6;
            moveX = 0;
            moveY = 0;
            if (invincible == 0) {
                invincible = 1;
                g.inv = g.spawn(std::make_unique<MarioInvincible>(g));
            }
        }
    } else if (dieType != 5) {
        currentMode = 0;
        g.stopGameplay();
        if (suit_ == 1 && dieType == 3) {
            moveX = 0;
            moveY = 0;
        }
    } else {
        vit = water_ ? -6 : -10;
    }
    return invincible != 0;
}

void MarioYoshi::changeMode(int modeId)
{
    replaceWithForm(currentMode != 0 ? modeId : 0);
    if (Entity* c = cape_.get()) game().removeClip(*c);
}

// ---------------------------------------------------------------------------
// Mario_5
// ---------------------------------------------------------------------------

void MarioFlight::init()
{
    Game& g = game();
    if (depthHint != 0) depth = depthHint;
    g.pushProcess(*this);
    pitch_ = 0;
    para_ = 0;
    h = 34; // no _Y adjustment
    w = 14;
    setBoxProbes();
    currentMode = 5;
    defaultLayer = g.level()->defaultLayer;
    frame = 2 + lr * 6 - 6;
}

void MarioFlight::act()
{
    static constexpr std::array<int, 6> kVitFrame{2, 4, 4, 6, 6, 8};
    static constexpr std::array<int, 6> kVitPara{0, 0, -8, -8, -14, -20};
    Game& g = game();
    const Input& in = g.input();
    action = 0;
    mode = g.level()->defaultMode + g.state.marioSuit + 1;
    const bool right = lr == 1;
    const double target = right ? 6 : -6;
    const bool forward = right ? in.right : in.left;
    const bool back = right ? in.left : in.right;
    if (vit >= 0) {
        if (forward) {
            if (pitch_ < 5) para_ = pitch_ += 0.5;
        } else if (back) {
            if (pitch_ > 0) {
                --pitch_;
            } else if (asInt(para_) != 0) {
                // Pulling out of a dive: swoop up by how far it went.
                if (right ? spd > 0 : spd < 0) vit = kVitPara[asInt(para_)];
                g.sound("flying");
                para_ = 0;
                pitch_ = 0;
            }
        } else if (asInt(pitch_) < 2) {
            para_ = pitch_ += 0.5;
        } else if (asInt(pitch_) > 2) {
            para_ = --pitch_;
        }
    }
    if (!in.carry) mode = 4; // not default_mode + 4
    action = asInt(pitch_);
    if (spd > target) --spd;
    else if (spd < target) ++spd;
    const int vf = kVitFrame[std::clamp(action, 0, 5)];
    if (vit < vf) vit += 2;
    else if (vit > vf) vit += -2;
    jump = 5;
    moveX = spd + (layer ? layer->spd : 0);
    moveY = vit + (layer ? layer->vit : 0);
}

void MarioFlight::step()
{
    x += moveX;
    y += moveY;
    frame = action + lr * 6 - 6 + 2;
    if (currentMode != mode) changeMode(mode);
}

void MarioFlight::hitRoof()
{
    game().sound("top_hit");
}

void MarioFlight::hitFloor()
{
    mode = 4;
}

bool MarioFlight::die(int dieType)
{
    Game& g = game();
    if (dieType < 4) {
        if ((invincible == 0 || dieType > 1) && g.state.marioSuit != 1) {
            mode += -4;
            g.state.marioSuit = 1;
            g.sound("enter_pipe");
            if (dieType == 3) {
                moveX = 0;
                moveY = 0;
            }
            if (invincible == 0) {
                invincible = 1;
                g.inv = g.spawn(std::make_unique<MarioInvincible>(g));
            }
        }
    } else if (dieType != 5) {
        currentMode = 0;
        g.stopGameplay();
    } else {
        vit = -10;
    }
    return invincible != 0;
}

void MarioFlight::changeMode(int modeId)
{
    if (modeId == 30) modeId = 29; // flying on an underwater level
    MarioBase* next = replaceWithForm(currentMode != 0 ? modeId : 0);
    next->action = 0;
}

// ---------------------------------------------------------------------------
// Mario_11..14, Mario_36..39
// ---------------------------------------------------------------------------

std::string_view MarioClimb::clipName() const
{
    static constexpr std::array<std::array<std::string_view, 4>, 2> kNames{
        {{"Mario_11", "Mario_12", "Mario_13", "Mario_14"}, {"Mario_36", "Mario_37", "Mario_38", "Mario_39"}}};
    return kNames[water_ ? 1 : 0][suit_ - 1];
}

void MarioClimb::init()
{
    Game& g = game();
    if (depthHint != 0) depth = depthHint;
    g.pushProcess(*this);
    actionFrame_ = 0;
    climbFrame_ = lr;
    const double standH = suit_ == 1 ? 20 : 34;
    y -= standH - h;
    h = standH;
    w = 14;
    setBoxProbes();
    currentMode = (water_ ? 25 : 0) + 10 + suit_;
    vit = 0;
    spd = 0;
    jumpOff = 0;
    defaultLayer = g.level()->defaultLayer;
    frame = lr + 1;
}

void MarioClimb::act()
{
    Game& g = game();
    const Input& in = g.input();
    double sx = 0;
    double sy = 0;
    action = 0;
    mode = g.level()->defaultMode + g.state.marioSuit;
    const double climb = water_ ? 2 : 3;
    if (in.right) {
        lr = 1;
        sx = 2;
        action = 1;
    } else if (in.left) {
        lr = 2;
        sx = -2;
        action = 1;
    }
    if (in.up) {
        sy = -climb;
        action = 1;
    } else if (in.down) {
        sy = climb;
        action = 1;
    }
    if (action == 1) {
        ++actionFrame_;
        climbFrame_ = (actionFrame_ - actionFrame_ / 8 * 8) / 4 + 1;
    }
    if (in.carry) {
        g.sound(water_ ? "swim" : "jump");
        sy = water_ ? -6 : -18;
        jumpOff = 1;
    }
    jump = 5;
    spd = sx;
    vit = sy;
    moveX = spd + (layer ? layer->spd : 0);
    moveY = vit + (layer ? layer->vit : 0);
}

void MarioClimb::step()
{
    x += moveX;
    y += moveY;
    frame = climbFrame_ + 1;
    if (currentMode != mode) changeMode(mode);
}

void MarioClimb::hitFloor()
{
    const int m = mode / 10;
    if (m == 1 || m == 3) mode += -10;
}

bool MarioClimb::die(int dieType)
{
    Game& g = game();
    if (suit_ == 1) {
        if (dieType < 5 && (invincible == 0 || dieType > 1)) {
            currentMode = 0;
            g.stopGameplay();
            if (dieType == 3) {
                moveX = 0;
                moveY = 0;
            }
        }
        return invincible != 0;
    }
    if (dieType < 4) {
        if ((invincible == 0 || dieType > 1) && g.state.marioSuit != 1) {
            mode -= suit_ - 1;
            g.state.marioSuit = 1;
            g.sound("enter_pipe");
            if (dieType == 3) {
                moveX = 0;
                moveY = 0;
            }
            // Mario_37 forgets to start the blinking.
            if (invincible == 0 && !(water_ && suit_ == 2)) {
                invincible = 1;
                g.inv = g.spawn(std::make_unique<MarioInvincible>(g));
            }
        }
    } else if (dieType != 5) {
        currentMode = 0;
        g.stopGameplay();
    }
    return invincible != 0;
}

void MarioClimb::changeMode(int modeId)
{
    MarioBase* next = replaceWithForm(currentMode != 0 ? modeId : 0);
    next->action = 0;
    next->crouch = 0;
    next->slide = 0;
    next->slope = 0;
}

// ---------------------------------------------------------------------------
// Mario_51..54
// ---------------------------------------------------------------------------

std::string_view MarioWall::clipName() const
{
    static constexpr std::array<std::string_view, 4> kNames{"Mario_51", "Mario_52", "Mario_53", "Mario_54"};
    return kNames[suit_ - 1];
}

void MarioWall::init()
{
    Game& g = game();
    if (depthHint != 0) depth = depthHint;
    g.pushProcess(*this);
    if (!phaseSet) {
        w = 14;
        h = size(); // no _Y adjustment
        vit = 0;
        spd = 0;
        wall = 0;
        top = 0;
        phaseSet = true;
        frame = lr * 3 - 3 + 2;
    } else {
        if (lr == 1) x += w - size();
        h = 14;
        w = size();
        frame = action + (lr * 3 - 3) + 1;
    }
    currentMode = 50 + suit_;
    defaultLayer = g.level()->defaultLayer;
    if (suit_ == 4) {
        // Mario_cape_3 copies Mario's position and frame on its first frame.
        Prop* c = g.spawn(std::make_unique<Prop>(g, "Mario_cape_3"));
        c->depth = depth - 1;
        c->x = x;
        c->y = y;
        c->frame = frame;
        cape_ = c;
    }
}

void MarioWall::moveCape(int frameId)
{
    Entity* c = cape_.get();
    if (!c) return;
    c->x = x;
    c->y = y;
    c->frame = frameId + 1;
}

void MarioWall::act()
{
    Game& g = game();
    const Input& in = g.input();
    const double lspd = layer ? layer->spd : 0;
    const double lvit = layer ? layer->vit : 0;
    action = 0;
    mode = g.level()->defaultMode + g.state.marioSuit;
    if (lr == 1) {
        spd = 6;
        if (wall == 2) {
            wall = 1;
            if (top - (y + h) >= -6) {
                wall = 2;
                vit = 0;
                if (top != y + h) {
                    mode += 50;
                    action = 3;
                    vit = top - (y + h);
                } else {
                    // Over the edge: stand up on top of the wall.
                    jump = 0;
                    y -= size() - h;
                    x -= 14 - w;
                    h = size();
                    w = 14;
                }
                moveX = spd + lspd;
                moveY = vit + lvit;
            }
        }
        if (wall == 1) {
            vit = -6;
            y -= 14 - h;
            x -= size() - w;
            h = 14;
            w = size();
            mode += 50;
            if (in.right) {
                action = 2;
                if (in.up || in.left) forceOff();
            } else {
                forceOff();
            }
            moveX = spd + lspd;
            moveY = vit + lvit;
            wall = 0;
        } else if (wall == 0) {
            jump = 5;
            action = 1;
            moveX = spd + 6 + lspd;
            moveY = vit + lvit;
        }
    } else {
        spd = -6;
        if (wall == 6) {
            wall = 4;
            if (top - (y + h) <= 6) {
                wall = 6;
                vit = 0;
                if (top != y + h) {
                    mode += 50;
                    action = 3;
                    vit = top - (y + h);
                } else {
                    jump = 0;
                    y -= size() - h;
                    h = size();
                    w = 14;
                }
                moveX = spd + lspd;
                moveY = vit + lvit;
            }
        }
        if (wall == 4) {
            y -= 14 - h;
            h = 14;
            w = size();
            vit = -6;
            mode += 50;
            if (in.left) {
                action = 2;
                if (in.up || in.right) forceOff();
            } else {
                forceOff();
            }
            moveX = spd + lspd;
            moveY = vit + lvit;
            wall = 0;
        } else if (wall == 0) {
            jump = 5;
            action = 1;
            moveX = spd + lspd;
            moveY = vit + lvit;
        }
    }
}

void MarioWall::forceOff()
{
    if (mode > 50) {
        mode += -50;
        jump = 5;
        if (lr == 2) x += size() - 14;
        h = size();
        w = 14;
        spd = 0;
    }
}

void MarioWall::collide()
{
    // No moving platforms here.
    Game& g = game();
    const Camera& cam = g.cam;
    double d = x + moveX + w / 2 - (-(cam.camX + cam.autoSpd) + 160);
    if (d * d > 19600) {
        moveX -= d >= 0 ? d - 140 : 140 + d;
        d = x + w / 2 - (-cam.camX + 160);
        if (d * d > 19600) die(3);
        else forceOff();
    }
    if (y > -cam.camY + 260) die(4);
    Layer* previous = layer;
    layer = defaultLayer;
    checkCol(previous ? previous->other : nullptr);
    checkCol(previous);
    if (layer != previous) checkCol(layer);
}

void MarioWall::checkCol(Layer* L)
{
    layerId = L;
    if (!L) return;
    constexpr double T = kTileSize;
    using H = TileHandlers;

    // The side probes report which corner touched (Right_col / Left_col return true on a hit).
    double ly = y - L->posY;
    double lx = x - L->posX - L->spd;
    int px = asInt((lx + moveX) / T);
    if (suit_ != 1) tileCall(L, asInt((ly + h / 2) / T), px, &H::right);
    if (tileCall(L, asInt(ly / T), px, &H::right)) {
        wall = 4;
        layer = L;
    } else {
        const int py = asInt((ly + (h - 1)) / T);
        if (tileCall(L, py, px, &H::right)) {
            top = py * T + L->posY + L->vit;
            layer = L;
            wall = 6;
        }
    }

    ly = y - L->posY;
    lx = x - L->posX - L->spd;
    px = asInt((lx + moveX + w - 1) / T);
    if (suit_ != 1) tileCall(L, asInt((ly + h / 2) / T), px, &H::left);
    if (tileCall(L, asInt(ly / T), px, &H::left)) {
        wall = 1;
        layer = L;
    } else {
        const int py = asInt((ly + (h - 1)) / T);
        if (tileCall(L, py, px, &H::left)) {
            top = py * T + L->posY + L->vit;
            layer = L;
            wall = 2;
        }
    }

    ly = y - L->posY - L->vit;
    lx = x + moveX - L->posX - L->spd;
    tileCall(L, asInt((ly + moveY) / T), asInt((lx + w / 2) / T), &H::upM);
    tileCall(L, asInt((ly + moveY) / T), asInt((lx + w - 1) / T), &H::up);
    tileCall(L, asInt((ly + moveY) / T), asInt(lx / T), &H::up);

    ly = y + (h - 1) - L->posY - L->vit;
    lx = x + moveX - L->posX - L->spd;
    tileCall(L, asInt((ly + moveY) / T), asInt((lx + w / 2) / T), &H::downM);
    tileCall(L, asInt((ly + moveY) / T), asInt(lx / T), &H::down);
    tileCall(L, asInt((ly + moveY) / T), asInt((lx + w - 1) / T), &H::down);
}

void MarioWall::step()
{
    x += moveX;
    y += moveY;
    const int f = action + (lr * 3 - 3);
    frame = f + 1;
    if (suit_ == 4) moveCape(f);
    if (currentMode != mode) changeMode(mode);
}

bool MarioWall::die(int dieType)
{
    Game& g = game();
    if (suit_ == 1) {
        if (dieType < 5 && (invincible == 0 || dieType > 1)) {
            currentMode = 0;
            g.stopGameplay();
            if (dieType == 3) moveX = 0;
        }
        return invincible != 0;
    }
    if (dieType < 4) {
        if ((invincible == 0 || dieType > 1) && g.state.marioSuit != 1) {
            mode -= suit_ - 1;
            g.state.marioSuit = 1;
            g.sound("enter_pipe");
            if (dieType == 3) moveX = 0;
            if (invincible == 0) {
                invincible = 1;
                g.inv = g.spawn(std::make_unique<MarioInvincible>(g));
            }
        }
    } else if (dieType != 5) {
        currentMode = 0;
        g.stopGameplay();
    }
    return invincible != 0;
}

void MarioWall::getOnWall(double pos, int wallDir)
{
    if (19 - pos >= 7 && (spd == 6 * wallDir || currentMode > 50)) {
        if (mode < 25) mode += 50;
    }
}

void MarioWall::changeMode(int modeId)
{
    const int next = currentMode != 0 ? modeId : 0;
    const int a = action;
    const bool keepPhase = next > 50;
    const int phase = wall;
    const double edge = top;
    Entity* c = cape_.get();
    MarioBase* form = replaceWithForm(next);
    if (c) game().removeClip(*c); // Cape.removeMovieClip()
    form->action = 2;
    if (keepPhase) {
        form->action = a;
        if (auto* wf = dynamic_cast<MarioWall*>(form)) {
            wf->phaseSet = true;
            wf->wall = phase;
            wf->top = edge;
        }
    }
}

// ---------------------------------------------------------------------------
// Mario_10
// ---------------------------------------------------------------------------

void MarioTransition::init()
{
    static constexpr std::array<int, 10> kActionFrame = {0, 1, 3, 5, 3, 0, 7, 9, 11, 9};
    Game& g = game();
    const int suit = g.state.marioSuit;

    y -= 40 - h;
    h = 40;
    w = 14;
    currentMode = 0;
    timer = -1;
    vit = 0;
    spd = 0;
    if (Entity* yo = yoshi.get()) {
        g.removeProcess(*yo);
        g.removeClip(*yo);
        yoshi = nullptr;
    }

    if (action > 0) {
        frame = kActionFrame[static_cast<size_t>(std::clamp(suit, 0, 9))] + lr + asInt(action / 6.0) * 12;
        g.pushProcess(*this);
        g.sound(action > 1 ? "enter_pipe" : "door2");
        if (action > 1) depth = g.getNextLowestDepth(0); // pipes: drawn behind the tiles

    } else {
        // Plain level start: become the level's default form straight away.
        changeMode(g.level()->defaultMode + suit); // removes this clip (never pushed)
    }
    if ((action == 6 || action == 7) && suit < 5) visible = false;
}

void MarioTransition::act()
{
    Game& g = game();
    const int defaultForm = g.level()->defaultMode + g.state.marioSuit;

    switch (action) {
    case 1: // door
        if (++timer < 20) mode = 10;
        else g.endLevel(LevelEnd::Exit);
        break;
    case 2: // out of a pipe, moving up
        if (++timer < 20) {
            mode = 10;
            vit = -2;
        } else {
            vit = 0;
            mode = defaultForm;
        }
        break;
    case 3: { // out of a pipe, moving down; waits longer for taller forms
        static constexpr std::array<int, 11> kDelay = {0, 13, 17, 17, 17, 0, 20, 20, 20, 20, 20};
        if (++timer < 20) {
            mode = 10;
            const int suit = std::clamp(g.state.marioSuit, 0, 10);
            if (timer >= 20 - kDelay[static_cast<size_t>(suit)]) vit = 2;
        } else {
            vit = 0;
            mode = defaultForm;
        }
        break;
    }
    case 4: // into a pipe, moving down
        if (++timer < 25) {
            mode = 10;
            vit = 2;
        } else {
            vit = 0;
            g.endLevel(LevelEnd::Exit);
        }
        break;
    case 5: // into a pipe, moving up
        if (++timer < 25) {
            mode = 10;
            vit = -2;
        } else {
            vit = 0;
            g.endLevel(LevelEnd::Exit);
        }
        break;
    case 6: // out of a pipe, moving right
        if (++timer < 20) {
            if (timer == 10) visible = true;
            mode = 10;
            spd = 2;
        } else {
            vit = 0;
            mode = defaultForm;
        }
        break;
    case 7: // out of a pipe, moving left
        if (++timer < 20) {
            mode = 10;
            if (timer == 10) visible = true;
            if (timer >= 3) spd = -2;
        } else {
            vit = 0;
            mode = defaultForm;
        }
        break;
    case 8: // into a pipe, moving left
        if (++timer < 20) {
            mode = 10;
            spd = timer > 9 ? 0 : -2;
        } else {
            vit = 0;
            g.endLevel(LevelEnd::Exit);
        }
        break;
    case 9: // into a pipe, moving right
        if (++timer < 20) {
            mode = 10;
            spd = timer > 9 ? 0 : 2;
        } else {
            vit = 0;
            g.endLevel(LevelEnd::Exit);
        }
        break;
    default: break;
    }
    moveX = spd;
    moveY = vit;
}

void MarioTransition::step()
{
    x += moveX;
    y += moveY;
    if (currentMode + 10 != mode) changeMode(mode);
}

void MarioTransition::changeMode(int modeId)
{
    Game& g = game();
    depth = g.getDepth(5);
    if (g.state.marioSuit > 5) {
        // Riding Yoshi: Yoshi comes back out with Mario (attached by code).
        if (auto yo = makeObject(g, 300, true)) {
            yo->x = x;
            yo->y = y + 20;
            yo->depth = depth - 2;
            yoshi = g.spawn(std::move(yo));
        }
    }
    MarioBase* next = replaceWithForm(modeId);
    next->action = 0;
}

// ---------------------------------------------------------------------------
// Mario_0
// ---------------------------------------------------------------------------

void MarioDead::init()
{
    Game& g = game();
    if (depthHint != 0) depth = depthHint;
    g.clearProcesses();
    g.pushProcess(*this);
    g.startMusic(14, false);
    y -= 20 - h;
    h = 20;
    w = 20;
    timer = 0;
    if (y < -g.cam.camY + 260) vit = -18; // hop up, unless he fell off the bottom
    lr = 0;
    frame = lr + 2;
}

void MarioDead::act()
{
    if (++timer < 15) return;

    Game& g = game();
    GameState& st = g.state;
    lr = (lr + 1) % 4;
    if (timer == 100) {
        // The original goes back to the world map here (or to the game-over
        // screen); this port just ends the level and lets the host decide.
        st.marioSuit = 1;
        g.endLevel(--st.live <= 0 ? LevelEnd::GameOver : LevelEnd::Death);
        // Entry_ID = Mid_Level != Level_ID ? 0 : 1
        g.setExitTarget(g.levelId(), st.midLevel != g.levelId() ? 0 : 1);
    }
    if (vit < 10) vit += 2;
    y += vit;
    frame = asInt(lr / 2.0) + 2;
}

// ---------------------------------------------------------------------------
// Mario_invincible
// ---------------------------------------------------------------------------

void MarioInvincible::init()
{
    Game& g = game();
    g.pushProcess(*this);
    Entity* m = g.cam.obj;
    modeAi = (m ? m->invincible : 0) - 1;
    timer = 25 + modeAi * 275;
    phase_ = -1;
    if (modeAi == 1) {
        musicAfter_ = g.pow ? g.pow->mode : g.state.musicId;
        g.startMusic(10, true);
    }
}

void MarioInvincible::act()
{
    static constexpr std::array<int, 5> kAlpha = {70, 50, 100, 70, 100};
    Game& g = game();
    Entity* m = g.cam.obj;
    if (--timer == 0 || !m || m->currentMode == 0 || m->invincible == 0) {
        if (m) {
            if (modeAi == 0) {
                m->alpha = 100;
            } else {
                m->colorFilter = 3; // Movement_x[3]
                g.startMusic(musicAfter_, true);
            }
            m->invincible = 0;
        }
        vanish();
    } else if (modeAi == 0) {
        phase_ = (phase_ + 1) % 5;
        m->alpha = kAlpha[static_cast<size_t>(phase_)];
    } else {
        phase_ = (phase_ + 1) % 4; // star palette cycling (render only)
        m->colorFilter = phase_;
    }
}

} // namespace smf2
