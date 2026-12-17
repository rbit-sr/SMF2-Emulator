// Bosses and what they leave behind:
//   tyle381  Mode_ai 0: the prize ball; touching it once it has landed clears
//            the level (music 12, goal exit at Timer 180).
//            Mode_ai 2: the princess popping up in the final boss's clown car.
//            Mode_ai 3: the princess after the final boss; walking up to her
//            starts the ending (Mode_ai 4 and anything else).
//   tyle382  Hopping boss: wakes up when Mario comes near, takes three stomps,
//            then explodes into a prize ball
//   tyle383  Final boss (a platform, _type 17) circling over the arena, calling
//            Goombas and a big ghost; six hits from thrown objects on its
//            head beat it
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

constexpr int kUndefinedModeAi = -1; // Mode_ai left undefined by the spawner

double camObjX(const Game& g)
{
    const Entity* m = g.cam.obj;
    return m ? m->x : kUndef;
}

class Prize final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle381");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            vit = 0;
            modeAi = 0;
            lr = 0;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        slope = 0;
        type = 5;
        jump = 5;
        // action = Mode_ai + 2; with Mode_ai undefined it is NaN and the clip stays on frame 1.
        action = modeAi == kUndefinedModeAi ? 0 : modeAi + 2;
        timer = 0;
        frame = modeAi == kUndefinedModeAi ? 1 : action;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera()) {
            vanish(); // never put back, even when placed as a tile
            return;
        }
        if (modeAi == 0) {
            mode = g.level()->defaultMode + 1;
            if (vit < 10) vit += 2;
        } else if (modeAi == 1) {
            spd = 0;
            vit = 0;
            if (timer == 0 && g.cam.obj) g.removeProcess(*g.cam.obj);
            if (timer == 160) {
                g.state.midLevel = 0;
                g.effect("Fade_in1", 0, 0);
            }
            if (++timer == 180 && g.levelId() != -1) {
                g.effect("Fade_out1", 0, 0);
                g.endLevel(LevelEnd::Goal);
                return;
            }
            if (timer == 200 && g.levelId() == -1) { // Load_Type 4: back to the level editor
                g.effect("Fade_out1", 0, 0);
                g.endLevel(LevelEnd::Goal);
                return;
            }
        } else if (modeAi == 2) {
            spd = 0;
            vit = 0;
            action = 4;
            if (++timer < 5) vit = -5;
            if (timer > 30) vit = 5;
            if (timer > 35) {
                vanish();
                return;
            }
        } else if (modeAi == 3) {
            spd = 0;
            vit = 2;
            h = 40;
            lr = camObjX(g) + 7 >= x + 10 ? 1 : -1;
            action = 10 + lr;
            if (jump != 0) action = 7 + lr;
        } else {
            spd = 0;
            vit = 0;
            if (++timer == 1 && g.cam.obj) g.removeProcess(*g.cam.obj);
            // Timers 1-9 grow a black window on _root.Hud; at 10 it shows
            // "Your adventure is over. ..." (visual only).
            if (timer == 10) g.effect("Text_window", 0, 0);
            if (timer == 300) g.effect("Fade_in1", 0, 0);
            if (timer == 320) {
                g.effect("Fade_out1", 0, 0);
                g.endLevel(LevelEnd::GameComplete);
                return;
            }
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void touch(Entity& obj) override
    {
        Game& g = game();
        if (modeAi == 0) {
            if (obj.type != 1) return;
            if (!overlaps(obj, 10, 10, 6, 6)) return;
            if (!(obj.currentMode > 0)) return;
            if (jump == 0) {
                action = 3;
                modeAi = 1;
                timer = 0;
                g.startMusic(12, false);
                obj.invincible = 0;
                obj.action = 0;
                obj.spd = 0;
            }
        } else if (modeAi == 3) {
            if (jump != 0 || obj.type != 1) return;
            const double dx = x + moveX + 10 - (obj.x + obj.moveX + obj.w / 2);
            const double rx = 30 + obj.w / 2;
            if (!(dx * dx < rx * rx) || !(dx * dx > 484)) return;
            const double dy = y + moveY + 20 - (obj.y + obj.moveY + obj.h / 2);
            const double ry = 20 + obj.h / 2;
            if (!(dy * dy < ry * ry)) return;
            if (obj.jump == 0) {
                modeAi = 4;
                timer = 0;
                obj.lr = dx >= 0 ? 1 : 2; // Mario turns to face her
                obj.invincible = 0;
                obj.action = 0;
                obj.spd = 0;
            }
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action;
        if (currentMode != mode) currentMode = mode;
    }
};

// Spawns a tyle381 at (px, py) with vit -10, Generated = true.
Actor* dropPrize(Game& g, double px, double py, int modeAi, int depth)
{
    auto p = std::make_unique<Prize>(g);
    p->x = px;
    p->y = py;
    p->modeAi = modeAi;
    p->vit = -10;
    p->generated = true;
    Actor* raw = g.spawn(std::move(p));
    raw->depth = depth;
    return raw;
}

class HopBoss final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle382");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 0;
            vit = 0;
        }
        w = 20;
        h = 28;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        slope = 0;
        side_ = 6 + g.random(15);
        type = 5;
        jump = 5;
        action = 5;
        hit_ = 0;
        y += 12;
        timer = 0;
        i_ = 0;
        modeAi = 2;
        frame = action;
    }

    bool die(int) override
    {
        Game& g = game();
        explode(x + 10 - 30, y + 10 - 17);
        const int d = g.getDepth(0);
        dropPrize(g, x, y, 0, d);
        vanish();
        return false;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera()) {
            respawnLater(382);
            return;
        }
        mode = g.level()->defaultMode + 1;
        if (modeAi == 0) {
            if (jump == 0) {
                dir = camObjX(g) + 7 >= x + 10 ? 5 + i_ : -(5 + i_);
                if (action == 2) {
                    if (spd != dir) {
                        if (spd == 0) {
                            timer = 0;
                            action = 3;
                        } else if (++timer >= 6 + g.random(6)) {
                            spd = dir;
                            timer = 0;
                        }
                    }
                    if (hit_ > 0 && --side_ == 0) {
                        side_ = 10 + g.random(15);
                        spd = 0;
                        if (g.random(100) < 30) {
                            h = 28;
                            y += 5;
                            action = 6;
                            timer = 0;
                        } else {
                            timer = 0;
                            action = 3;
                        }
                    }
                } else if (action == 3) {
                    if (++timer > 10) {
                        spd = dir;
                        action = 2;
                        vit = -18;
                        timer = 0;
                    }
                } else if (++timer > 4) {
                    action = 5;
                    if (timer == 16) {
                        modeAi = 1;
                        timer = 29;
                    }
                }
            } else {
                spd = dir;
            }
            if (vit < 10) vit += 2;
        } else if (modeAi == 1) {
            if (++timer >= 20) {
                action = 4;
                if (timer >= 30) {
                    if (hit_ == 3) {
                        die(1);
                        return; // the rest only writes to the removed clip
                    }
                    action = 5;
                    if (timer == 60) {
                        dir = camObjX(g) + 7 >= x + 10 ? 5 + i_ : -(5 + i_);
                        spd = dir;
                        vit = -14;
                    }
                    if (timer >= 63) action = 6;
                    if (timer >= 68) {
                        h = 33;
                        y += -5;
                        timer = 0;
                        action = 2;
                        modeAi = 0;
                    }
                    if (vit < 10) vit += 2;
                }
            }
        } else {
            action = 5;
            const double d = camObjX(g) + 7 - (x + 10);
            if (d * d < 30000) {
                g.startMusic(15, true);
                modeAi = 1;
                timer = 29;
            }
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void checkCol(Layer* L) override { probeBoxTall(L, 16); }

    void touch(Entity& obj) override
    {
        static constexpr std::array<int, 7> kHalfW{0, 0, 10, 10, 10, 20, 16};
        const double dx = x + moveX + 10 - (obj.x + obj.moveX + obj.w / 2);
        const double rx = (action >= 0 && action < 7 ? kHalfW[action] : kUndef) + obj.w / 2;
        if (!(dx * dx < rx * rx)) return;
        const double dy = y + moveY + 10 - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 10 + obj.h / 2;
        if (!(dy * dy < ry * ry)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (obj.y + obj.h <= y) {
                if (!(obj.vit >= 0)) return;
                if (action <= 3) {
                    ++hit_;
                    i_ = 0;
                    g.sound("chuck_hit");
                    spd = 0;
                    vit = 0;
                    timer = 0;
                    action = 4;
                    h = 28;
                    y += 5;
                    ++modeAi;
                    obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                    obj.vit = stompVit();
                    hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                } else if (action > 4) {
                    obj.die(1);
                }
            } else if (obj.invincible != 2 && action != 4) {
                obj.die(1);
            }
        } else if (obj.type == 4) {
            obj.die(1);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action;
        if (currentMode != mode) currentMode = mode;
    }

private:
    int side_ = 0;
    int hit_ = 0; // Hit
    int i_ = 0;
};

// tyle383. Its origin is the centre of the 50x70 car (riding box); the head
// hitbox is 55 px above it, the bottom (deadly) box 40 px below.
// _root.level.bgoomba1 / bgoomba2 / bball1 are clips it attached by name;
// the original tests bgoomba1 twice where it means both.
class FinalBoss final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle383");
        g.pushProcess(*this);
        g.pushPlatform(*this);
        g.startMusic(9, true);
        if (!generated) {
            rememberSpawnTile();
            g.level()->setGraph(spawnY, spawnX, 0);
            g.swapToTop(*this, 2);
        }
        w = 80;
        h = 80;
        type = 17;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        lr = -1;
        x += 40;
        y += 50;
        angle_ = 0;
        rayon_ = 40;
        centerX_ = x - 120;
        centerY_ = y;
        moveY0_ = 0;
        moveX0_ = 0;
        orbitLeft_ = 360;
        i_ = 0;
        timer = 0;
        spd = 4;
        dir = 1;
        vit = 0;
        slope = 0;
        side_ = 0;
        jump = 5;
        hit_ = 0;
        action = 0;
        modeAi = 7;
        y += -200;
        frame = action + 3 + lr;
    }

    bool die(int) override
    {
        Game& g = game();
        explode(x + 10 - 30, y + 10 - 17);
        dropPrize(g, x, y, kUndefinedModeAi, g.getDepth(0));
        vanish();
        return false;
    }

    void platformCol(Entity& obj) override
    {
        const double dx = x + moveX - (obj.x + obj.moveX + obj.w / 2);
        const double rx = 25 + obj.w / 2;
        if (!(dx * dx < rx * rx)) return;
        double dy = y + moveY - (obj.y + obj.moveY + obj.h / 2);
        const double ry = 35 + obj.h / 2;
        if (!(dy * dy <= ry * ry)) return;
        dy = y - (obj.y + obj.h / 2);
        if (dy * dy < ry * ry) {
            obj.spd = 0;
            obj.moveX = dx >= 0 ? x - 25 + moveX - (obj.x + obj.w) : x + moveX + 25 - obj.x;
        } else {
            obj.moveY = dy >= 0 ? y - 35 + moveY - (obj.y + obj.h) : y + 35 + moveY - obj.y;
            if (obj.y + obj.h <= y) {
                obj.moveX += moveX;
                obj.jump = 0;
                obj.slope = 0;
                obj.vit = moveY >= 0 ? moveY : 0;
            } else if (obj.vit <= 0) {
                obj.vit = 0;
            }
        }
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera(10, 10, 72900, 100000)) {
            if (!generated) g.level()->setGraph(spawnY, spawnX, 383);
            g.sound("explodes"); // explodefx
            vanish();
            return;
        }
        mode = g.level()->defaultMode + 1;
        const bool noGoomba = !bgoomba1_; // "bgoomba1 == null || bgoomba1 == null"
        if (modeAi == 0) {
            rayon_ = 120;
            action = 3;
            spd = 5;
            vit = 0;
            if (noGoomba && ++timer >= 180) {
                modeAi = 4;
                spd = 0;
                vit = 0;
                timer = 0;
                side_ = 0;
            }
            face(camObjX(g) + 7 >= x + 10 ? 1 : -1);
            advance(spd);
            dir = angle_ > 180 ? -1 : 1;
            orbit();
            vit = centerY_ + moveY0_ * dir - y;
            spd = centerX_ + moveX0_ - x;
        } else if (modeAi == 1) {
            i_ = (i_ + 1) % 2;
            dir = camObjX(g) + 7 >= x + 10 ? 6 : -6;
            action = 3;
            vit = 0;
            rayon_ = 40;
            if (noGoomba && --orbitLeft_ == 0) {
                modeAi = 4;
                orbitLeft_ = 360;
                timer = 0;
            }
            if (!bball1_ && ++timer >= 100 + g.random(80) && y < centerY_) {
                lr = asInt(dir / 6);
                modeAi = 5;
                timer = 0;
            }
            face(asInt(dir / 6));
            if (spd < dir) spd += i_;
            else if (spd > dir) spd += -i_;
            advance(16);
            orbit();
            vit = centerY_ + moveY0_ - y;
        } else if (modeAi == 2) {
            action = 3;
            if (jump == 0) {
                dir = camObjX(g) + 7 >= x + 10 ? 4 : -4;
                lr = asInt(dir / 4);
                vit = -22;
            } else if (noGoomba && ++timer >= 180 && y <= centerY_ && y + vit >= centerY_) {
                dir = camObjX(g) + 7 >= x + 10 ? 4 : -4;
                lr = asInt(dir / 4);
                modeAi = 4;
                vit = centerY_ - y;
                timer = 0;
                side_ = 0;
            }
            jump = 5;
            spd = dir;
            if (vit < 10) vit += 2;
            if (--side_ <= 0) side_ = 10 + g.random(40);
            else if (side_ < 5) action = 6;
            if (y + 5 + vit > centerY_ + 90) { // lands on the arena floor
                vit = centerY_ + 90 - (y + 5);
                g.sound("Bullet_bill");
                jump = 0;
            }
            const double d = x + spd - centerX_;
            if (d * d > 14400) {
                spd -= d >= 0 ? d - 120 : d + 120;
                dir *= -1;
                lr = asInt(dir / 4);
            }
        } else if (modeAi == 3) {
            spd = 0;
            vit = 0;
            angle_ = 0;
            dir = 0;
            action = 9;
            if (++timer > 12) {
                action = 0;
                if (timer == 22) {
                    auto p = std::make_unique<Prize>(g); // "peach"
                    p->y = y - 40 + moveY;
                    p->x = x - 15;
                    p->vit = 0;
                    p->modeAi = 2;
                    p->generated = true;
                    g.spawn(std::move(p))->depth = depth - 2;
                }
                if (timer > 70 && timer < 120) backToCentre(true);
                if (timer > 120) {
                    action = 12;
                    if (timer > 132) {
                        action = 3;
                        timer = 0;
                        modeAi = hit_ / 2;
                    }
                }
            }
        } else if (modeAi == 4) {
            spd = 0;
            vit = 0;
            if (++timer > 10) {
                action = 9;
                if (timer > 22) {
                    action = 0;
                    if (timer == 30) {
                        if (!bgoomba1_) bgoomba1_ = callGoomba(x + moveX, 2);
                        if (!bgoomba2_) bgoomba2_ = callGoomba(x - 20 + moveX, -2);
                    }
                    if (timer > 50) {
                        action = 12;
                        if (timer > 62) {
                            action = 3;
                            modeAi = hit_ / 2; // Timer is not reset
                        }
                    }
                }
            }
        } else if (modeAi == 5) {
            spd = 0;
            vit = 0;
            if (++timer > 10) {
                action = 9;
                if (timer > 22) {
                    action = 0;
                    if (timer >= 30) {
                        if (timer < 48) rotation += 10 * lr;
                        if (timer == 58 && !bball1_) {
                            std::unique_ptr<Actor> b = makeBigEerie(g, centerY_ + 130);
                            b->y = y - 30;
                            b->x = x - 30;
                            b->dir = 0;
                            b->lr = camObjX(g) + 7 >= x + 10 ? 1 : -1;
                            Actor* raw = g.spawn(std::move(b));
                            raw->depth = depth - 1;
                            bball1_ = raw;
                        }
                        if (timer >= 78) {
                            if (timer < 96) rotation += -10 * lr;
                            if (timer > 100) {
                                action = 12;
                                if (timer > 112) {
                                    action = 3;
                                    timer = 0;
                                    modeAi = 1;
                                }
                            }
                        }
                    }
                }
            }
        } else if (modeAi == 6) {
            spd = 0;
            if (++timer >= 30) {
                if (timer < 48) rotation += 10 * lr;
                if (timer == 58) {
                    g.startMusic(13, false);
                    if (Entity* b = bgoomba1_.get()) b->die(4);
                    if (Entity* b = bgoomba2_.get()) b->die(4);
                    auto p = std::make_unique<Prize>(g); // the princess, named bball1
                    p->y = y + 20;
                    p->x = x - 10;
                    p->modeAi = 3;
                    p->generated = true;
                    Actor* raw = g.spawn(std::move(p));
                    raw->depth = g.getDepth(0);
                    bball1_ = raw;
                }
            }
            if (timer >= 78) {
                if (vit < 10) vit += 2; // falls away
            } else {
                backToCentre(false);
            }
        } else if (modeAi == 7) { // entrance: sinks to the centre line
            spd = 0;
            vit = 0;
            action = 0;
            if (y < centerY_) {
                vit = 1;
            } else if (++timer >= 100) {
                action = 12;
                if (timer >= 112) {
                    action = 3;
                    if (timer >= 158) {
                        modeAi = 0;
                        side_ = 4;
                        timer = 0;
                    }
                }
            }
        } else { // 8: hit
            spd = 0;
            vit = 0;
            if (++timer == 30) {
                action = 3;
                timer = 0;
                modeAi = hit_ % 2 != 1 ? 3 : hit_ / 2;
            }
        }
        moveY = vit;
        moveX = spd;
    }

    void collide() override {}

    void touch(Entity& obj) override
    {
        if (overlaps(obj, 0, 40, 25, 5) && obj.currentMode > 0) {
            if (obj.type == 1) obj.die(1);
            else if (modeAi == 2 && !obj.carrier) obj.die(4);
        }
        double dx = 0;
        if (!overlaps(obj, 0, -55, 28, 18, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) {
            obj.die(1);
        } else if (obj.type < 4 && action == 3) {
            timer = 0;
            side_ = 0;
            obj.lr = -lr;
            obj.die(1);
            action = 15;
            modeAi = ++hit_ != 6 ? 8 : 6;
            Game& g = game();
            g.sound("chuck_hit");
            hitStar(dx >= 0 ? x + moveX - 30 : x + moveX + 10, obj.y + obj.moveY + obj.h / 2 - 10);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
    }

private:
    // Turning around takes 10 frames; the turn frame (6) shows for the last 4.
    void face(int want)
    {
        if (lr != want) {
            if (++side_ == 10) lr = want;
        } else if (side_ > 0) {
            if (--side_ < 4) action = 6;
        }
    }

    void advance(double by)
    {
        angle_ += by;
        angle_ -= asInt(angle_ / 360) * 360;
    }

    void orbit()
    {
        const double a = angle_ * std::numbers::pi / 180;
        moveY0_ = asInt(rayon_ * std::sin(a) / 3);
        moveX0_ = asInt(rayon_ * std::cos(a));
    }

    // Back to Center_y at 2 px a frame. setTimer: Timer = 120 on arrival.
    void backToCentre(bool setTimer)
    {
        if (y >= centerY_) {
            vit = -2;
            if (y + vit <= centerY_) {
                vit = centerY_ - y;
                if (setTimer) timer = 120;
            }
        } else if (y <= centerY_) {
            vit = 2;
            if (y + vit >= centerY_) {
                vit = centerY_ - y;
                if (setTimer) timer = 120;
            }
        }
    }

    Entity* callGoomba(double gx, int gdir)
    {
        Actor* gb = attachObject(311, gx, y - 55 + moveY);
        if (!gb) return nullptr;
        gb->vit = -12;
        gb->dir = gdir;
        gb->generated = true;
        return gb;
    }

    double angle_ = 0;
    double rayon_ = 40;
    double centerX_ = 0;
    double centerY_ = 0;
    int moveY0_ = 0;     // Movement_y[0]
    int moveX0_ = 0;     // Movement_x[0]
    int orbitLeft_ = 360; // Movement_x[1]
    int i_ = 0;
    int side_ = 0;
    int hit_ = 0;
    Ref<> bgoomba1_;
    Ref<> bgoomba2_;
    Ref<> bball1_;
};

} // namespace

std::unique_ptr<Actor> makeBoss(Game& game, int graph)
{
    switch (graph) {
    case 381: return std::make_unique<Prize>(game);
    case 382: return std::make_unique<HopBoss>(game);
    case 383: return std::make_unique<FinalBoss>(game);
    default: return nullptr;
    }
}

} // namespace smf2
