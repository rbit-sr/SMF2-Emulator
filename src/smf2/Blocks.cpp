// Ports of DefineSprite_2250_Hit_box and DefineSprite_2271_Box_object (frames 1-9).
#include "Blocks.h"

#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"

#include <array>

namespace smf2 {

namespace {

// Movement_x: per Hit_box Type, the [graph, map] the block becomes afterwards.
// 211/1 is the used ("empty") block; 0/0 means the block is gone.
constexpr std::array<std::array<int, 2>, 12> kHitResult = {{
    {211, 1}, {0, 0}, {211, 1}, {211, 1}, {211, 1}, {211, 1},
    {66, 55}, {67, 55}, {211, 1}, {385, 59}, {0, 0}, {211, 1},
}};
constexpr std::array<int, 3> kHitBounce = {-3, 4, 2}; // Movement_y

constexpr double T = kTileSize;

} // namespace

// ---------------------------------------------------------------------------
// Hit_box
// ---------------------------------------------------------------------------

HitBox::HitBox(Game& game, Layer& parent, double x_, double y_, int hitType)
    : Entity{game}, parent_{&parent}, hitType_{hitType}
{
    x = x_;
    y = y_;
}

void HitBox::init()
{
    game().pushProcess(*this);
    spawnX_ = asInt(x / T);
    spawnY_ = asInt(y / T);
    y += -3;
    step_ = -1;
    frame = hitType_ + 2;
}

void HitBox::ai()
{
    if (++step_ == 3) {
        Game& g = game();
        g.removeProcess(*this);
        if (hitType_ != 1) {
            std::array<int, 2> result{0, 0};
            if (hitType_ >= 0 && hitType_ < static_cast<int>(kHitResult.size())) {
                result = kHitResult[static_cast<size_t>(hitType_)];
            }
            if (result[0] == 211 && g.pow) result = {241, 3}; // P-switch: becomes a coin
            parent_->setTile(spawnY_, spawnX_, result[0], result[1]);
            g.attachTile(*parent_, spawnY_, spawnX_);
        } else {
            // Turn block: spins for a while as its own object, passable.
            parent_->setTile(spawnY_, spawnX_, 0, 0);
            auto box = std::make_unique<TurnBox>(g, *parent_, spawnX_ * T, spawnY_ * T);
            g.spawn(std::move(box), parent_)->depth = g.getDepth(0);
        }
        g.removeClip(*this);
    } else {
        y += kHitBounce[static_cast<size_t>(step_)];
    }
}

void HitBox::spritesCol(Entity& o)
{
    const double dx = x + parent_->posX + 10 - (o.x + o.moveX + o.w / 2);
    const double hw = 10 + o.w / 2;
    if (dx * dx < hw * hw) {
        const double dy = y + parent_->posY + 10 - (o.y + o.moveY + o.h / 2);
        const double hh = 10 + o.h / 2;
        if (dy * dy < hh * hh && o.currentMode > 0) {
            o.die(5);
        }
    }
}

// ---------------------------------------------------------------------------
// Box_object
// ---------------------------------------------------------------------------

BoxObject::BoxObject(Game& game, Layer& parent, double x_, double y_, int boxType)
    : Entity{game}, parent_{&parent}, boxType_{boxType}
{
    x = x_;
    y = y_;
}

void BoxObject::init()
{
    Game& g = game();
    g.pushProcess(*this);
    spawnX_ = asInt(x / T);
    spawnY_ = asInt(y / T);
    frame = boxType_ + 1;

    // The script on frame Type + 1.
    switch (boxType_) {
    case 1:
        vit = -14;
        g.addCoin();
        g.sound("coins");
        break;
    case 2:
    case 3:
    case 4:
    case 5:
        visible = false;
        timer_ = 0;
        g.sound("power_up_box");
        break;
    case 6:
        vit = -12;
        g.sound("power_up_box");
        break;
    case 7:
        g.sound("window");
        g.emit({EventKind::MessageBox, "open"});
        lockKey_ = 0;
        break;
    case 8:
        vit = -4;
        y += -10;
        vineRow_ = asInt((y - 10) / T);
        g.sound("power_up_box");
        break;
    default:
        break;
    }
}

void BoxObject::finish()
{
    game().removeProcess(*this);
    game().removeClip(*this);
}

void BoxObject::ai()
{
    Game& g = game();
    switch (boxType_) {
    case 1: // coin: rises, then turns into 10 points
        if (vit < 0) {
            vit += 2;
        } else {
            g.addPoint(10, false, false, true, spawnX_ * T + 7 + parent_->posX, spawnY_ * T - 20 + parent_->posY);
            finish();
        }
        y += vit;
        break;

    case 2: // mushroom  (Tyle303)
    case 3: // flower    (Tyle304)
    case 4: // feather   (Tyle305)
    case 5: // star      (Tyle306)
        if (y > spawnY_ * T - 20) {
            y += -2;
            if (++timer_ == 3) visible = true;
        } else {
            const double sx = spawnX_ * T + parent_->posX + parent_->spd;
            // Mushroom and flower appear on top of the block; feather and star at their current height.
            const double sy = (boxType_ <= 3 ? spawnY_ * T - 20 : y) + parent_->posY + parent_->vit;
            if (std::unique_ptr<Actor> item = makeObject(g, 301 + boxType_, true)) {
                item->x = sx;
                item->y = sy;
                if (boxType_ == 4) item->vit = -14; // the feather pops up
                Actor* p = g.spawn(std::move(item));
                p->depth = g.getDepth(0);
            }
            finish();
        }
        break;

    case 6: // Yoshi egg (Tyle333)
        if (vit < 0) {
            vit += 2;
        } else {
            const double ex = x + parent_->posX + parent_->spd;
            const double ey = y + parent_->posY + parent_->vit;
            if (std::unique_ptr<Actor> egg = makeObject(g, 333, true)) {
                egg->x = ex;
                egg->y = ey;
                egg->vit = 0;
                g.spawn(std::move(egg))->depth = g.getDepth(0);
            } else {
                g.emit({EventKind::SpawnSprite, "Tyle333 (egg)", 333, ex, ey, 1});
            }
            finish();
        }
        y += vit;
        break;

    case 7: { // message box: stays open while Mario is near
        const Entity* p = g.cam.obj;
        if (!p) break;
        const double dx = x + 10 + parent_->posX - (p->x + 7);
        const double dy = y + 10 + parent_->posY - p->y;
        if (dx * dx < 2000 && dy * dy < 14400 && lockKey_ < 2) {
            if (g.input().down) {
                if (lockKey_ == 0) {
                    lockKey_ = 1;
                    // Carrier.refresh(1) pages the text window and returns true at
                    // the end. The window is not ported, so it never reports done.
                    g.emit({EventKind::MessageBox, "page"});
                }
            } else {
                lockKey_ = 0;
            }
        } else {
            g.emit({EventKind::MessageBox, "close"});
            finish();
        }
        break;
    }

    case 8: { // vine: grows upward, writing vine tiles (36) until it hits something
        const int row = asInt((y + vit) / T);
        const int col = asInt((x + 10) / T);
        if (row != vineRow_) {
            parent_->setTile(vineRow_, col, 36, kColVine); // graphic 36: the vine
            vineRow_ = row;
        } else if (parent_->mapAt(row, col) != kColEmpty) {
            finish();
        }
        y += vit;
        break;
    }

    default:
        break;
    }
}

} // namespace smf2
