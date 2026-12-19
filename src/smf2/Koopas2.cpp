// More Koopas:
//   tyle326  Super Koopa taking off from the ground (caped: Mode_ai 9 drops a feather)
//   tyle337  Super Koopa swooping down and back up
//   tyle327  blue Koopa without its shell: slides, kicks shells (Die(7))
//   tyle335  Rex: two stomps (tall, then squashed)
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

namespace smf2 {

namespace {

// tyle326 / tyle337: _type 11, no tile collision. jump is the target height.
class SuperKoopa final : public Actor {
public:
    SuperKoopa(Game& g, bool swoop) : Actor{g}, swoop_{swoop} {}

    void init() override
    {
        Game& g = game();
        setClip(swoop_ ? "tyle337" : "tyle326");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            modeAi = spawnX % 2 != 0 ? 9 : 0;
        }
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        const Entity* m = g.cam.obj;
        const double toward = (m ? m->x : kUndef) + 7 >= x + 10 ? 5 : -5;
        if (swoop_) {
            spd = toward;
            lr = asInt(spd / 5);
        } else {
            spd = 0;
            vit = 0;
            dir = toward;
            lr = asInt(dir / 5);
        }
        slope = 0;
        type = 11;
        jump = asInt(swoop_ ? y + 100 : y - 20);
        if (swoop_) vit = dir = 4;
        action = 0;
        i_ = 0;
        timer = 0;
        frame = action + 3 + lr + modeAi;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = modeAi <= 0 ? 1 : 4;
        eater.holdingId = 318;
        frame = modeAi + action + 3 + lr;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            if (dieType != 6) {
                spd = lr > 0 ? 2 : -2;
                vit = -10;
            } else {
                spd = 0;
                vit = 0;
            }
            action = 6;
            step();
            becomeDead();
            if (modeAi > 0 && dieType == 6) {
                // The caped one leaves a walking Koopa and its feather.
                if (Actor* k = attachObject(327, x, y)) {
                    k->slide = 0;
                    k->dir = lr >= 0 ? 2 : -2;
                }
                auto f = makeObject(g, 305, true);
                f->x = x;
                f->y = y - 16;
                f->vit = -14;
                g.spawn(std::move(f));
                vanish();
            }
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
            respawnLater(swoop_ ? 337 : 326);
            return;
        }
        mode = g.level()->defaultMode + 1;
        if (swoop_) {
            action = 3;
            if (dir >= 0 && y == jump) dir *= -1;
            i_ = (i_ + 1) % 2;
            if (vit < dir) vit += i_;
            else if (vit > dir) vit -= i_;
        } else if (++timer < 20) { // run up
            if (spd < dir) ++spd;
            else if (spd > dir) --spd;
            if (timer == 19) vit = -8;
        } else { // fly, levelling off at jump
            if (vit < 4) vit += 1;
            if (vit > 0) {
                action = 3;
                if (y + vit >= jump) vit = jump - y;
            }
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
    }

    void collide() override {}

    void deadAct() override
    {
        if (!fallDead()) frame = action + 3 + lr;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (obj.y + obj.h <= y) {
                if (obj.vit >= 0) {
                    obj.moveY = y + moveY + (swoop_ ? 0 : 5) - (obj.y + obj.h);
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
            obj.die(1);
            g.addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = modeAi + action + 3 + lr;
        if (currentMode != mode) currentMode = mode;
    }

private:
    bool swoop_;
    int i_ = 0;
};

// tyle327 (blue Koopa, turns at ledges) and tyle335 (Rex).
class Walker2 final : public Actor {
public:
    Walker2(Game& g, bool rex) : Actor{g}, rex_{rex} {}

    void init() override
    {
        Game& g = game();
        setClip(rex_ ? "tyle335" : "tyle327");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            if (rex_) {
                dir = -2;
                slide = 0;
            } else {
                slide = spawnX % 2 != 0 ? 1 : 0;
                dir = -2 + 2 * slide;
            }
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
        lr = rex_ ? (spd >= 0 ? 1 : -1) : (spd > 0 ? 1 : -1);
        slope = 0;
        type = 5;
        jump = 5;
        timer = 0;
        action = 0;
        deadType_ = 0;
        frame = 2;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = rex_ ? 335 : 312;
        frame = rex_ ? 3 + action + lr : 6 + lr;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType == 5) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            if (deadType_ == 0) {
                spd = lr > 0 ? 2 : -2;
                vit = -10;
                if (rex_) action += 6;
                else action = 6;
            } else {
                lr = 0;
                spd = 0;
                vit = 0;
                action = 0;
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

protected:
    void act() override
    {
        if (!nearCamera()) {
            respawnLater(rex_ ? 335 : 327);
            return;
        }
        mode = game().level()->defaultMode + 1;
        if (rex_) {
            if (spd != dir) {
                spd = dir *= -1;
                lr *= -1;
            }
        } else {
            action = 0;
            if (slide == 0) {
                if (timer == 0) {
                    if (spd != dir) {
                        spd = dir *= -1;
                        lr *= -1;
                    }
                } else { // kicking a shell
                    spd = 0;
                    action = 3;
                    if (--timer < 5) action = 12;
                }
            } else {
                action = 9;
                double target;
                if (jump == 0) {
                    lr = spd > 0 ? 1 : -1;
                    if (slope == 0 && spd == 0) {
                        action = 0;
                        spd = dir = lr >= 0 ? 2 : -2;
                        slide = 0;
                        target = spd;
                    } else {
                        target = slope;
                    }
                } else {
                    target = spd;
                }
                if (spd < target) ++spd;
                else if (spd > target) --spd;
            }
        }
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        if (rex_) slope = 0; // the blue Koopa keeps its slope for sliding
    }

    void deadAct() override
    {
        if (deadType_ == 0) {
            if (fallDead()) return;
        } else if (++timer == 30) {
            vanish();
            return;
        }
        frame = action + 3 + lr;
    }

    void checkCol(Layer* L) override { probeBox(L, !rex_ && slide == 0); } // no ledge stop while sliding

    void touch(Entity& obj) override
    {
        if (rex_) rexTouch(obj);
        else koopaTouch(obj);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
        if (currentMode != mode) currentMode = mode;
    }

private:
    void koopaTouch(Entity& obj)
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (obj.y + obj.h <= y) {
                if (obj.vit >= 0) {
                    obj.moveY = y + 5 - (obj.y + obj.h);
                    obj.vit = stompVit();
                    if (g.state.marioSuit < 5) {
                        deadType_ = 1;
                        timer = 0;
                        hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                        die(1);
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
        } else if (obj.type < 4) {
            // A resting shell: stop, then kick it 6 frames later.
            if (slide == 0 && obj.jump == 0) {
                if (timer == 0) {
                    dx = x + 10 - (obj.x + obj.w / 2);
                    timer = 10;
                    spd = 0;
                } else if (timer == 4) {
                    obj.lr = dx >= 0 ? -1 : 1;
                    g.sound("hit1");
                    obj.die(7);
                }
            }
        } else if (obj.type == 4) {
            obj.die(1);
            g.addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
        } else if (obj.type < 10) {
            if (slide == 0 && ((dx < 0 && spd > 0) || (dx > 0 && spd < 0))) spd = 0;
        }
    }

    void rexTouch(Entity& obj)
    {
        const double tall = 5 - action / 3.0 * 5; // 5 while tall, 0 once squashed
        const double dx = x + moveX + 10 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 10 + obj.w / 2;
        if (!(dx * dx < rx * rx)) return;
        const double dy = y + moveY + 10 - tall - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 10 + tall + obj.h / 2;
        if (!(dy * dy < ry * ry)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (obj.y + obj.h <= y - tall * 2) {
                if (obj.vit >= 0) {
                    obj.moveY = y - tall * 2 + moveY + 5 - (obj.y + obj.h);
                    obj.vit = stompVit();
                    if (g.state.marioSuit < 5) {
                        if (action == 0) {
                            action = 3;
                            spd = dir *= 1.5;
                            g.addPoint(100, true, true, true, x - 2, y - 10);
                        } else {
                            deadType_ = 1;
                            die(1);
                        }
                        hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y - tall * 2 + moveY - 10);
                    } else {
                        g.addPoint(100, true, false, true, x - 2, y - 10 - tall);
                        die(4);
                    }
                }
            } else if (obj.invincible != 2 && obj.slide == 0) {
                obj.die(1);
            } else {
                die(1);
            }
        } else if (obj.type < 4 && (obj.dir != 0 || obj.carrier)) {
            lr = dx <= 0 ? 1 : -1;
            if (obj.carrier || obj.type == 3) {
                obj.lr = -lr;
                obj.die(1);
            } else {
                hitStar(x + moveX + w / 2 - 10, obj.y + obj.moveY + obj.h / 2 - 10);
            }
            die(1);
        } else if (obj.type == 4) {
            obj.die(1);
            g.addPoint(100, true, true, true, x - 2, y - 10 - tall);
            die(2);
        } else if (obj.type < 10) {
            if (slide == 0 && ((dx < 0 && spd > 0) || (dx > 0 && spd < 0))) spd = 0;
        }
    }

    bool rex_;
    int deadType_ = 0;
};

} // namespace

std::unique_ptr<Actor> makeKoopa2(Game& game, int graph)
{
    switch (graph) {
    case 326: return std::make_unique<SuperKoopa>(game, false);
    case 337: return std::make_unique<SuperKoopa>(game, true);
    case 327: return std::make_unique<Walker2>(game, false);
    case 335: return std::make_unique<Walker2>(game, true);
    default: return nullptr;
    }
}

} // namespace smf2
