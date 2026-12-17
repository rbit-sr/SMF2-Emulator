#include "Actor.h"

#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "Tiles.h"

namespace smf2 {

void Actor::ai()
{
    if (dead_) {
        deadAct();
    } else {
        act();
    }
}

void Actor::levelCol()
{
    collide();
}

void Actor::spritesCol(Entity& other)
{
    if (!spritesColDeleted) touch(other);
}

void Actor::update()
{
    if (!updateDeleted) step();
}

void Actor::becomeDead(bool keepUpdate)
{
    dead_ = true;
    checkColDeleted = true;
    spritesColDeleted = true;
    updateDeleted = !keepUpdate;
}

void Actor::collide()
{
    standardLevelCol();
}

void Actor::checkCol(Layer* L)
{
    probeBox(L);
}

void Actor::standardLevelCol()
{
    Layer* previous = layer;
    layer = defaultLayer;
    if (checkColDeleted) return; // calling a deleted check_col does nothing
    checkCol(previous ? previous->other : nullptr);
    checkCol(previous);
    if (layer != previous) checkCol(layer);
}

bool Actor::tileCall(Layer* L, int py, int px, TileFn TileHandlers::*which)
{
    if (!alive() || !L) return false;
    const TileHandlers* t = tileHandlers(L->mapAt(py, px));
    return t && t->*which && (t->*which)(*this, px, py);
}

void Actor::probeBox(Layer* L, bool ledgeTurn)
{
    layerId = L;
    if (!L) return;
    constexpr double T = kTileSize;
    using H = TileHandlers;

    double ly = y - L->posY;
    double lx = x - L->posX - L->spd;
    tileCall(L, asInt(ly / T), asInt((lx + moveX) / T), &H::right);
    tileCall(L, asInt((ly + (h - 1)) / T), asInt((lx + moveX) / T), &H::right);

    ly = y - L->posY;
    lx = x - L->posX - L->spd;
    tileCall(L, asInt(ly / T), asInt((lx + moveX + colRight) / T), &H::left);
    tileCall(L, asInt((ly + (h - 1)) / T), asInt((lx + moveX + colRight) / T), &H::left);

    ly = y - L->posY - L->vit;
    lx = x + moveX - L->posX - L->spd;
    tileCall(L, asInt((ly + moveY) / T), asInt((lx + colMid) / T), &H::upM);
    tileCall(L, asInt((ly + moveY) / T), asInt((lx + colRight) / T), &H::up);
    tileCall(L, asInt((ly + moveY) / T), asInt(lx / T), &H::up);

    ly = y + (h - 1) - L->posY - L->vit;
    lx = x + moveX - L->posX - L->spd;
    const int row = asInt((ly + moveY) / T);
    if (!tileCall(L, row, asInt((lx + colMid) / T), &H::downM) && ledgeTurn) {
        if (tileCall(L, row, asInt((x - L->posX - L->spd + colMid) / T), &H::downM)) {
            moveX = 0;
            moveY = 0;
            lx = x + moveX - L->posX - L->spd;
            spd = 0;
        }
    }
    tileCall(L, asInt((ly + moveY) / T), asInt(lx / T), &H::down);
    tileCall(L, asInt((ly + moveY) / T), asInt((lx + colRight) / T), &H::down);
}

void Actor::probeBoxTall(Layer* L, double midY)
{
    if (midY < 0) midY = h / 2;
    layerId = L;
    if (!L) return;

    auto probe = [this, L](int py, int px, TileFn TileHandlers::*which) {
        if (!alive()) return;
        if (const TileHandlers* t = tileHandlers(L->mapAt(py, px)); t && t->*which) (t->*which)(*this, px, py);
    };
    constexpr double T = kTileSize;

    double ly = y - L->posY;
    double lx = x - L->posX - L->spd;
    probe(asInt(ly / T), asInt((lx + moveX) / T), &TileHandlers::right);
    probe(asInt((ly + midY) / T), asInt((lx + moveX) / T), &TileHandlers::right);
    probe(asInt((ly + (h - 1)) / T), asInt((lx + moveX) / T), &TileHandlers::right);

    ly = y - L->posY;
    lx = x - L->posX - L->spd + colRight;
    probe(asInt(ly / T), asInt((lx + moveX) / T), &TileHandlers::left);
    probe(asInt((ly + midY) / T), asInt((lx + moveX) / T), &TileHandlers::left);
    probe(asInt((ly + (h - 1)) / T), asInt((lx + moveX) / T), &TileHandlers::left);

    ly = y - L->posY - L->vit;
    lx = x + moveX - L->posX - L->spd;
    probe(asInt((ly + moveY) / T), asInt((lx + colMid) / T), &TileHandlers::upM);
    probe(asInt((ly + moveY) / T), asInt((lx + colRight) / T), &TileHandlers::up);
    probe(asInt((ly + moveY) / T), asInt(lx / T), &TileHandlers::up);

    ly = y + (h - 1) - L->posY - L->vit;
    lx = x + moveX - L->posX - L->spd;
    probe(asInt((ly + moveY) / T), asInt((lx + colMid) / T), &TileHandlers::downM);
    probe(asInt((ly + moveY) / T), asInt(lx / T), &TileHandlers::down);
    probe(asInt((ly + moveY) / T), asInt((lx + colRight) / T), &TileHandlers::down);
}

bool Actor::nearCamera(double ox, double oy, double rx2, double ry2) const
{
    const Camera& cam = game().cam;
    const double dx = x + ox - (-cam.camX + kStageCentreX);
    const double dy = y + oy - (-cam.camY + kStageCentreY);
    return dx * dx < rx2 && dy * dy < ry2;
}

bool Actor::belowScreen(double margin) const
{
    return y > -game().cam.camY + margin;
}

bool Actor::overlaps(const Entity& o, double cx, double cy, double rx, double ry, double* outDx, double* outDy) const
{
    const double dx = x + moveX + cx - (o.x + o.moveX + o.w / 2);
    const double hx = rx + o.w / 2;
    if (outDx) *outDx = dx;
    if (!(dx * dx < hx * hx)) return false;
    const double dy = y + moveY + cy - (o.y + o.moveY + o.h / 2);
    const double hy = ry + o.h / 2;
    if (outDy) *outDy = dy;
    return dy * dy < hy * hy;
}

void Actor::claimSpawn()
{
    Game& g = game();
    rememberSpawnTile();
    g.level()->setGraph(spawnY, spawnX, 0);
    g.swapToTop(*this);
}

void Actor::respawnLater(int graph)
{
    if (!generated) game().level()->setGraph(spawnY, spawnX, graph);
    vanish();
}

void Actor::hitStar(double px, double py)
{
    game().effect("Hit_star", px, py);
}

void Actor::explode(double px, double py)
{
    game().effect("Explode", px, py);
    game().sound("explodes");
}

Actor* Actor::attachObject(int graph, double px, double py)
{
    Game& g = game();
    std::unique_ptr<Actor> a = makeObject(g, graph, true);
    if (!a) {
        g.emit({EventKind::SpawnSprite, {}, graph, px, py, 1});
        return nullptr;
    }
    a->x = px;
    a->y = py;
    Actor* p = g.spawn(std::move(a));
    p->depth = g.getDepth(0);
    return p;
}

bool Actor::carriedMove(int frameId, bool kickSetsLr)
{
    Entity* c = carrier.get();
    if (!c) return false;
    Game& g = game();
    const Input& in = g.input();
    double hx = 0;
    double hy = 0;
    if (c->holdingAt(frameId, hx, hy)) { // undefined offsets leave _x/_y alone (NaN)
        x = c->x + hx;
        y = c->y + hy;
    }
    if (in.carry) {
        c->mode += 15;
        return false;
    }
    bool thrown = false;
    auto kick = [&] {
        dir = spd = c->x + c->w / 2 > x + 10 ? -8 : 8;
        if (kickSetsLr) lr = asInt(dir / 8);
    };
    if (in.down) {
        if (c->slope != 0) {
            vit = c->vit;
            kick();
        }
    } else if (in.up) {
        vit = -18;
        c->action = 90;
        thrown = true;
    } else {
        vit = c->vit >= 0 ? 0 : c->vit;
        kick();
        c->action = 90;
        thrown = true;
    }
    x = c->lr != 1 ? c->x - 20 : c->x + c->w;
    if (thrown) {
        g.sound("hit1");
        hitStar(c->lr != 1 ? x + 5 : x - 5, y);
    }
    c->holding = nullptr;
    carrier = nullptr;
    return true;
}

double Actor::stompVit() const
{
    return game().input().up ? -18 : -10;
}

void Actor::vanish()
{
    game().removeProcess(*this);
    game().removeClip(*this);
}

bool Actor::shellHit(Entity& obj, double dx)
{
    if (!(obj.type < 4 && (obj.dir != 0 || obj.carrier))) return false;
    lr = dx <= 0 ? -1 : 1;
    if (obj.carrier || obj.type == 3) {
        obj.lr = -lr;
        obj.die(1);
    }
    hitStar(x + moveX + w / 2 - 10, obj.y + obj.moveY + obj.h / 2 - 10);
    die(1);
    return true;
}

void Actor::hurtMario(Entity& obj)
{
    if (obj.invincible != 2) obj.die(1);
    else die(1);
}

bool Actor::fallDead()
{
    if (vit < 10) vit += 2;
    x += spd;
    y += vit;
    if (belowScreen()) {
        vanish();
        return true;
    }
    return false;
}

} // namespace smf2
