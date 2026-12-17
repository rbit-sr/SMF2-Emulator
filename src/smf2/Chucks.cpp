// Chargin' Chucks and their balls:
//   tyle321  charges at Mario after looking around; six stomps to defeat
//   tyle322  jumps and claps when Mario is 3 tiles up (even column), or hops
//            towards Mario (odd column)
//   tyle323  pitches baseballs (even column) or kicks footballs (odd)
//   Football, Baseball
// Stomping 322/323 turns them into a stunned tyle321.
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>

namespace smf2 {

namespace {

class Chuck final : public Actor {
public:
    Chuck(Game& g, int graph) : Actor{g}, graph_{graph} {}

    void init() override
    {
        Game& g = game();
        setClip(graph_ == 321 ? "tyle321" : graph_ == 322 ? "tyle322" : "tyle323");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            lr = -1;
            if (graph_ == 321) action = 3;
            else if (graph_ == 322) action = 0;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        dir = 0;
        spd = 0;
        slope = 0;
        type = 5;
        jump = 5;
        if (graph_ == 321) {
            timer = 0;
        } else {
            // spawn_x % 2 (undefined spawn_x when generated: NaN != 0)
            modeAi = generated || spawnX % 2 != 0 ? 1 : 0;
            if (graph_ == 323) {
                action = modeAi * 12;
                timer = modeAi * 20;
            } else {
                timer = 0;
            }
        }
        found_ = 1;
        hits_ = 0;
        frame = action + 3 + lr;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (graph_ == 321) g.stopSound("chuck");
        if (dieType == 1 || dieType > 4) {
            if (graph_ == 321 && dieType == 6) {
                spd = 0;
                vit = 0;
                g.addPoint(800, false, true, true, x - 2, y - 10);
            } else {
                if (graph_ == 323) g.addPoint(100, true, true, true, x - 2, y - 10);
                spd = lr > 0 ? 2 : -2;
                vit = -10;
                if (graph_ != 323) g.addPoint(100, true, true, true, x - 2, y - 10);
            }
            lr = 0;
            action = graph_ == 322 ? 6 : 9;
            step();
            becomeDead();
        } else if (dieType == 2) {
            spawnCoin(g, x + 10 + moveX - 7, y + 10 + moveY - 10);
            vanish();
        } else {
            explode(x + 10 + moveX - 30, y + 10 + moveY - 17);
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
            if (!generated) g.level()->setGraph(spawnY, spawnX, graph_);
            if (graph_ == 321) g.stopSound("chuck");
            vanish();
            return;
        }
        mode = g.level()->defaultMode + 1;
        const Entity* m = g.cam.obj;
        const double mx = m ? m->x : kUndef;
        const double my = m ? m->y : kUndef;
        const double mh = m ? m->h : kUndef;
        switch (graph_) {
        case 321: charge(mx + 7 - (x + 10), my + mh / 2 - (y + 10)); break;
        case 322: jumper(mx + 7 - (x + 10), y - (my + mh)); break;
        default: pitcher(mx + 7 - (x + 10), y - (my + mh)); break;
        }
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void deadAct() override
    {
        if (!fallDead()) frame = 3 + action + lr;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 12, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (obj.y + obj.h <= y) {
                if (obj.vit >= 0) stomped(obj);
            } else if (obj.invincible != 2) {
                obj.die(1);
            } else {
                die(1);
            }
        } else if (obj.type < 4 && (obj.dir != 0 || obj.carrier)) {
            lr = dx <= 0 ? -1 : 1;
            if (obj.carrier || obj.type == 3) {
                obj.lr = -lr;
                obj.die(1);
            }
            hitStar(x + moveX + w / 2 - 10, obj.y + obj.moveY + obj.h / 2 - 10);
            die(1);
        } else if (obj.type == 4) {
            obj.die(4);
        }
        (void)g;
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
        if (currentMode != mode) currentMode = mode;
    }

private:
    void stomped(Entity& obj)
    {
        Game& g = game();
        obj.moveY = y + moveY - (obj.y + obj.h);
        if (graph_ != 321) vit = 0;
        obj.vit = -18;
        const double starX = obj.x + obj.moveX + obj.w / 2 - 10;
        if (graph_ == 321) {
            g.stopSound("chuck");
            if (++hits_ < 6) {
                g.sound("hit_type2");
                if (action == 0) g.sound("chuck_hit");
                if (action != 9) {
                    timer = 0;
                    action = 9;
                }
                hitStar(starX, y + moveY - 20);
            } else {
                hitStar(starX, y + moveY - 20);
                g.sound("hit1");
                die(6);
            }
            return;
        }
        // 322/323 become a stunned charging Chuck.
        if (Actor* c = attachObject(321, x + moveX, y + moveY)) {
            c->lr = lr;
            c->action = 9;
        }
        hitStar(starX, y + moveY - 20);
        g.sound("chuck_hit");
        g.sound("hit_type2");
        vanish();
    }

    // tyle321: dx/dy from the Chuck's centre to Mario's.
    void charge(double dx, double dy)
    {
        Game& g = game();
        if (action == 0) {
            if (found_ == 0) {
                if (jump == 0) {
                    if (spd != dir) { // hit a wall: hop
                        spd = dir;
                        vit = -14;
                    }
                    if ((spd > 0 && dx < 0) || (spd < 0 && dx > 0) || dy * dy > 14440) {
                        timer = 20;
                        vit = 0;
                        action = 0;
                        found_ = 1;
                    }
                } else {
                    spd = dir;
                }
            } else {
                if (dy * dy < 6400 && ((lr < 0 && dx < 0) || (lr > 0 && dx > 0))) found_ = 0;
                if (spd != dir || ++timer >= 30) {
                    if (found_ != 0 && jump == 0) {
                        timer = 0;
                        g.stopSound("chuck");
                        action = 3;
                        dir = 0;
                    }
                }
            }
        } else if (action == 3) { // looking around
            spd = 0;
            if (++timer == 10) {
                timer = 0;
                lr *= -1;
                if (++found_ == 4) {
                    found_ = 1;
                    action = 6;
                }
            }
            if (dy * dy < 6400 && ((lr < 0 && dx < 0) || (lr > 0 && dx > 0))) {
                found_ = 0;
                action = 6;
                timer = 0;
            }
        } else if (action == 6) { // about to charge
            spd = 0;
            if (++timer == 4) {
                timer = 0;
                action = 0;
                g.sound("chuck", 99);
                spd = dir = lr != -1 ? 5 : -5;
            }
        } else { // stunned
            spd = 0;
            if (++timer == 16) {
                timer = 0;
                action = 3;
            }
        }
    }

    // tyle322: dy = Chuck's top minus Mario's feet.
    void jumper(double dx, double dy)
    {
        Game& g = game();
        lr = dx >= 0 ? 1 : -1;
        if (modeAi == 0) {
            if (jump == 0) {
                action = 0;
                if (asInt(dy / kTileSize) == 3) {
                    vit = -18;
                    action = 3;
                    g.sound("spring");
                }
            } else if (action == 3 && vit >= -4) {
                g.stopSound("spring");
                g.sound("chuck_clap");
                action = 6;
            }
        } else if (jump == 0) {
            if (action == 0) {
                if (++timer == 30) {
                    g.sound("spring");
                    spd = dir = lr * 6;
                    timer = 0;
                    vit = -16;
                    action = 3;
                }
            } else {
                spd = 0;
                action = 0;
            }
        }
    }

    // tyle323
    void pitcher(double dx, double dy)
    {
        Game& g = game();
        lr = dx >= 0 ? 1 : -1;
        auto baseball = [&] {
            auto b = std::make_unique<Baseball>(g);
            b->y = y;
            b->x = x + (lr >= 0 ? 17 : -7);
            b->dir = lr * 6;
            g.spawn(std::move(b));
        };
        if (modeAi == 0) {
            if (jump == 0) {
                action = 0;
                if (asInt(dy / kTileSize) == 3) {
                    vit = -14;
                    action = 3;
                    timer = 0;
                } else if (++timer > 10) {
                    action += 6;
                    if (timer == 15) baseball();
                    if (timer == 18) timer = 0;
                }
            } else if (action > 2) {
                if (vit == 0) {
                    action = 9;
                    if (++timer == 7) {
                        timer = 0;
                    } else {
                        if (timer == 5) baseball();
                        vit = -2;
                    }
                }
            }
        } else if (++timer > 40) {
            if (jump == 0 || action == 15) {
                if (timer == 41) {
                    auto f = std::make_unique<Football>(g);
                    f->y = y;
                    f->x = x + lr * 20;
                    f->dir = lr * 4;
                    g.spawn(std::move(f));
                } else if (timer == 46) {
                    action = 15;
                } else if (timer == 50) {
                    timer = 0;
                    action = 12;
                }
            } else {
                timer = 0;
            }
        }
    }

    int graph_;
    int found_ = 1; // Found
    int hits_ = 0;  // Hit
};

} // namespace

// ---------------------------------------------------------------------------

void Football::init()
{
    Game& g = game();
    setClip("Football");
    g.pushProcess(*this);
    g.swapToTop(*this);
    w = 20;
    h = 20;
    setBoxProbes();
    defaultLayer = g.level()->defaultLayer;
    layer = defaultLayer;
    currentMode = 0;
    mode = 0;
    spd = 0;
    vit = 0;
    lr = 0;
    slope = 0;
    type = 10;
    jump = 5;
    action = 0;
    timer = 0;
    frame = action + 3 + lr;
}

void Football::act()
{
    Game& g = game();
    const Camera& cam = g.cam;
    const double dx = x + 10 - (-cam.camX + 160);
    const double dy = y + 10 - (-cam.camY + 120);
    if (!(dx * dx < 28900 && dy * dy < 16900)) {
        vanish();
        return;
    }
    mode = g.level()->defaultMode + 1;
    static constexpr std::array<int, 3> kBounce = {-10, -16, -12};
    if (lr == 0) {
        if (++timer == 6) { // kicked
            g.sound("hit1");
            hitStar(x + 10 + lr * 10 - 10, y + 10 - 10);
            spd = dir;
            lr = 1;
            vit = -10;
        }
    } else {
        if (spd != dir) spd = dir *= -1;
        if (jump == 0) {
            lr *= -1;
            vit = kBounce[static_cast<size_t>(g.random(3))];
        }
    }
    if (vit < 10) vit += 2;
    moveX = spd + (layer ? layer->spd : 0);
    moveY = vit + (layer ? layer->vit : 0);
    jump = 5;
    slope = 0;
}

bool Football::eated(Entity& eater)
{
    eater.holding = this;
    eater.holdingDelay = 6;
    eater.holdingType = 1;
    eater.holdingId = 318;
    depth = eater.depth - 1;
    game().removeProcess(*this);
    return true;
}

void Football::touch(Entity& obj)
{
    double dx = 0;
    if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
    if (!(obj.currentMode > 0)) return;
    Game& g = game();
    if (obj.type == 1) {
        if (obj.y + obj.h <= y) {
            if (obj.vit >= 0) {
                obj.moveY = y + 5 + moveY - (obj.y + obj.h);
                obj.vit = stompVit();
                if (g.state.marioSuit < 5) {
                    hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                    die(6);
                } else {
                    g.addPoint(100, true, false, true, x - 2, y - 10);
                    die(4);
                }
            }
        } else if (obj.invincible != 2) {
            obj.die(1);
        } else {
            die(1);
        }
    } else if (obj.type < 4 && (obj.dir != 0 || obj.carrier)) {
        lr = dx <= 0 ? -1 : 1;
        if (obj.carrier || obj.type == 3) {
            obj.lr = -lr;
            obj.die(1);
        }
        hitStar(x + moveX + w / 2 - 10, obj.y + obj.moveY + obj.h / 2 - 10);
        die(1);
    } else if (obj.type == 4) {
        g.addPoint(100, true, true, true, x - 2, y - 10);
        obj.die(1);
        die(2);
    }
}

bool Football::die(int dieType)
{
    Game& g = game();
    if (dieType == 1 || dieType > 5) {
        g.addPoint(100, true, true, true, x - 2, y - 10);
        if (dieType != 6) {
            spd = lr > 0 ? 2 : -2;
            vit = -10;
        } else {
            spd = 0;
            vit = 0;
        }
        step();
        becomeDead();
    } else if (dieType == 2) {
        spawnCoin(g, x + 10 + moveX - 7, y + 10 + moveY - 10);
        vanish();
    } else {
        explode(x + 10 + moveX - 30, y + 10 + moveY - 17);
        vanish();
    }
    currentMode = 0;
    return false;
}

void Football::deadAct()
{
    if (!fallDead()) frame = 3 + lr;
}

void Football::step()
{
    x += moveX;
    y += moveY;
    frame = action + 3 + lr;
    if (currentMode != mode) currentMode = mode;
}

// ---------------------------------------------------------------------------

void Baseball::init()
{
    Game& g = game();
    setClip("Baseball");
    g.pushProcess(*this);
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
    type = 10;
    jump = 5;
    counter_ = 0;
    frame = counter_ + 2;
}

void Baseball::act()
{
    const Camera& cam = game().cam;
    const double dx = x + 5 - (-cam.camX + 160);
    const double dy = y + 5 - (-cam.camY + 120);
    if (dx * dx < 28900 && dy * dy < 16900) {
        spd = dir;
        counter_ = (counter_ + 1) % 4;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
    } else {
        vanish();
    }
}

void Baseball::touch(Entity& obj)
{
    if (overlaps(obj, 5, 5, 5, 5) && obj.currentMode > 0 && obj.type == 1) obj.die(1);
}

bool Baseball::die(int dieType)
{
    if (dieType != 5) {
        Game& g = game();
        if (dieType != 3) step();
        g.effect("Explode2", x + 5 - 10, y + 5 - 10);
        vanish();
        currentMode = 0;
    }
    return false;
}

void Baseball::step()
{
    x += moveX;
    y += moveY;
    frame = counter_ + 2;
}

std::unique_ptr<Actor> makeChuck(Game& game, int graph)
{
    if (graph >= 321 && graph <= 323) return std::make_unique<Chuck>(game, graph);
    return nullptr;
}

} // namespace smf2
