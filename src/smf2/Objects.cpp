// The object factory and the small objects Mario creates directly.
#include "Objects.h"

#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "ObjectsInternal.h"

namespace smf2 {

std::unique_ptr<Actor> makeObject(Game& game, int graph, bool generated)
{
    std::unique_ptr<Actor> a = makeEnemy(game, graph);
    if (a) a->generated = generated;
    return a;
}

// ---------------------------------------------------------------------------
// Fireball (DefineSprite_2328_Fireball)
// ---------------------------------------------------------------------------

void Fireball::init()
{
    Game& g = game();
    g.pushProcess(*this);
    setClip("Fireball");
    w = 10;
    h = 10;
    setBoxProbes();
    defaultLayer = g.level()->defaultLayer;
    layer = defaultLayer;
    currentMode = 0;
    mode = 0;
    vit = 0;
    spd = dir;
    lr = 0;
    slope = 0;
    type = 4;
    jump = 5;
    frame = 2;
}

void Fireball::act()
{
    Game& g = game();
    const Camera& cam = g.cam;
    const double dx = x + 5 - (-cam.camX + 160);
    const double dy = y + 5 - (-cam.camY + 120);
    if (dx * dx < 28900 && dy * dy < 16900) {
        mode = g.level()->defaultMode + 1;
        if (spd != dir) die(3); // stopped by a wall
        if (!alive()) return;
        if (jump == 0) vit = -10;
        if (vit < 8) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    } else {
        --g.fireballs;
        vanish();
    }
}

bool Fireball::die(int dieType)
{
    if (dieType == 5) return false;
    Game& g = game();
    --g.fireballs;
    if (dieType != 3) step();
    if (dieType > 2) g.sound("top_hit");
    g.effect("Explode2", x + 5 - 10, y + 5 - 10);
    vanish();
    currentMode = 0;
    return false;
}

void Fireball::step()
{
    x += moveX;
    y += moveY;
    frame = 2;
    if (currentMode != mode) currentMode = mode;
}

// ---------------------------------------------------------------------------
// Turn_box (DefineSprite_384_Turn_box). Not a process: frame 1 jumps to frame
// 3, frame 14 calls ai(), which either restores the block (after 12 rounds)
// or jumps back to frame 2.
// ---------------------------------------------------------------------------

TurnBox::TurnBox(Game& game, Layer& parent, double x_, double y_) : Entity{game}, parent_{&parent}
{
    x = x_;
    y = y_;
    w = kUndef;
    h = kUndef;
}

void TurnBox::init()
{
    spawnX_ = asInt(x / kTileSize);
    spawnY_ = asInt(y / kTileSize);
    counter_ = 0;
    frame = 3; // this.gotoAndPlay(3)
    game().addTimeline(*this);
}

void TurnBox::timeline()
{
    if (++frame == 14) ai();
}

void TurnBox::ai()
{
    Game& g = game();
    if (++counter_ == 12) {
        bool blocked = false;
        for (size_t i = 0; i < g.processes().size(); ++i) {
            const Entity* o = g.processes()[i]->entity();
            if (!o || !o->alive()) continue; // an empty Object: NaN, no hit
            const double dx = x + parent_->posX + 10 - (o->x + o->w / 2);
            const double rx = 10 + o->w / 2;
            if (!(dx * dx < rx * rx)) continue;
            const double dy = y + parent_->posY + 10 - (o->y + o->h / 2);
            const double ry = 10 + o->h / 2;
            if (dy * dy < ry * ry && o->currentMode > 0) {
                blocked = true;
                break;
            }
        }
        if (!blocked) {
            parent_->setTile(spawnY_, spawnX_, 55, kColBlock); // graphic 55: the used block
            if (g.checkIfInScreen(*parent_, spawnX_, spawnY_)) g.attachTile(*parent_, spawnY_, spawnX_);
            g.removeClip(*this);
            return;
        }
        counter_ = 10;
    }
    frame = 2; // gotoAndPlay(2)
}

// ---------------------------------------------------------------------------
// Coin (DefineSprite_2331_Coin)
// ---------------------------------------------------------------------------

Coin* spawnCoin(Game& game, double px, double py)
{
    auto c = std::make_unique<Coin>(game);
    c->x = px;
    c->y = py;
    c->generated = true;
    return game.spawn(std::move(c));
}

void Coin::init()
{
    Game& g = game();
    g.pushProcess(*this);
    setClip("Coin");
    if (!generated) {
        claimSpawn();
        spd = 0;
        dir = 0;
    } else {
        const Entity* cam = g.cam.obj;
        const double camX = cam ? cam->x : kUndef;
        dir = spd = camX + 7 >= x + 10 ? -2 : 2;
    }
    w = 14;
    h = 20;
    setBoxProbes();
    defaultLayer = g.level()->defaultLayer;
    layer = defaultLayer;
    currentMode = 0;
    mode = 0;
    vit = -10;
    slope = 0;
    frame = 2;
}

void Coin::act()
{
    if (nearCamera(7, 10)) {
        mode = game().level()->defaultMode + 1;
        if (spd == 0) spd = dir *= -1;
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    } else {
        vanish();
    }
}

bool Coin::eated(Entity& eater)
{
    eater.holding = this;
    eater.holdingDelay = 6;
    eater.holdingType = 4;
    depth = eater.depth - 1;
    frame = 3;
    game().removeProcess(*this);
    return true;
}

void Coin::touch(Entity& obj)
{
    // Unlike most objects, the coin tests its own position without move_x/y.
    const double dx = x + w / 2 - (obj.x + obj.moveX + obj.w / 2);
    const double rx = w / 2 + obj.w / 2;
    if (!(dx * dx < rx * rx)) return;
    const double dy = y + h / 2 - (obj.y + obj.moveY + obj.h / 2);
    const double ry = h / 2 + obj.h / 2;
    if (!(dy * dy < ry * ry)) return;
    if (obj.type == 1 && obj.currentMode > 0) {
        powerUp(obj);
        vanish();
    }
}

void Coin::powerUp(Entity&)
{
    Game& g = game();
    g.addCoin();
    g.sound("coins");
    g.addPoint(100, false, false, true, x - 2, y - 10);
}

bool Coin::die(int dieType)
{
    if (dieType == 5) {
        vit = -10;
    } else {
        game().effect("Explode", x + 7 + moveX - 30, y + 10 + moveY - 17);
        vanish();
    }
    return false;
}

void Coin::step()
{
    x += moveX;
    y += moveY;
    if (currentMode != mode) currentMode = mode;
}

} // namespace smf2
