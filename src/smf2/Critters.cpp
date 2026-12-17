// Assorted enemies with their own movement but the common hit rules:
//   Tyle369  Torpedo launcher: a hand that lowers a tyle338 and lets go
//   tyle338  Bullet (Mode_ai 0) / torpedo (Mode_ai 1, carried by Tyle369)
//   tyle351  Fish swimming straight with a small bob
//   tyle348  Spark crawling around the edges of blocks
//   tyle366  Big fish chasing Mario in water, flopping on land
//   tyle318  Monty Mole; tyle319 / tyle320 the spots it jumps out of
//   tyle334  Slow spark a big Mario can stomp
//   tyle331  Swooper
//   tyle371  Tile helper: copies the graphic on its left, map id above + 1
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>

namespace smf2 {

namespace {

constexpr double T = kTileSize;

// ---------------------------------------------------------------------------
// tyle338: _type 11, no tile collision. Mode_ai 1 is the torpedo: 40 wide,
// it sinks to vit = Side (3) after release, then levels off.
// ---------------------------------------------------------------------------
class Torpedo final : public Actor {
public:
    using Actor::Actor;

    int side = 0; // Side

    void init() override
    {
        Game& g = game();
        setClip("tyle338");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            carrier = nullptr;
            dir = -5;
            modeAi = 0;
            side = 0;
        }
        w = 20 + modeAi * 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        vit = 0;
        lr = dir >= 0 ? 1 : -1;
        slope = 0;
        type = 11;
        jump = 5;
        action = modeAi * 6;
        frame = action + 3 + lr;
    }

    bool die(int dieType) override
    {
        if (dieType == 1 || dieType > 5) {
            game().addPoint(100, true, true, true, x - 2, y - 10);
            if (dieType != 6) {
                spd = lr > 0 ? 2 : -2;
                vit = -10;
            } else {
                spd = 0;
                vit = 0;
            }
            action += 3;
            currentMode = 0;
            step();
            becomeDead();
        } else if (dieType == 4) {
            explode(x + 10 + moveX - 30, y + 10 + moveY - 17);
            vanish();
        }
        return false;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!(nearCamera(w / 2, 10) || side == 3)) {
            respawnLater(338);
            return;
        }
        if (carrier) return;
        if (modeAi == 0) {
            spd = dir;
        } else {
            action = 9;
            if (spd < dir) ++spd;
            else if (spd > dir) --spd;
            if (vit < side) {
                ++vit;
            } else if (vit > side) {
                --vit;
            } else if (side != 0) {
                depth = g.getDepth(0);
                side = 0;
            }
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        frame = 3 + action + lr;
    }

    void touch(Entity& obj) override
    {
        if (!overlaps(obj, w / 2, 10, w / 2, 10)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (obj.y + obj.h <= y && modeAi == 0) {
                if (obj.vit >= 0) {
                    obj.moveY = y + moveY - (obj.y + obj.h);
                    obj.vit = stompVit();
                    if (g.state.marioSuit < 5) {
                        hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                        die(6);
                    } else {
                        g.addPoint(100, true, false, true, x - 2, y - 10);
                        die(4);
                    }
                }
            } else {
                hurtMario(obj);
            }
        }
        if (obj.type == 4) obj.die(4);
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
    }
};

// Tyle369: the launcher. Frame 0 waits (10 frames), then holds a new torpedo
// while dipping 30px; at Timer 20 it lets go, and after 40 starts over with
// a 50-frame pause. _type 11, no collision of its own.
class TorpedoLauncher final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("Tyle369");
        g.pushProcess(*this);
        claimSpawn();
        depth = g.getNextLowestDepth(0);
        held_ = nullptr;
        currentMode = 0;
        vit = 0;
        spd = 0;
        type = 11;
        action = 2;
        x += 10;
        y += -30;
        jump = asInt(y);
        phase_ = 0;
        timer = 0;
        frame = 2;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!(nearCamera() || phase_ == 1)) {
            g.level()->setGraph(spawnY, spawnX, 369);
            vanish();
            return;
        }
        double target = 0;
        vit = 0;
        if (phase_ == 0) {
            target = jump;
            if (++timer == 10) {
                action = 2;
                timer = 0;
                phase_ = 1;
                auto t = std::make_unique<Torpedo>(g);
                t->generated = true;
                t->x = x + 10 - 20;
                t->y = y + 10;
                t->modeAi = 1;
                t->carrier = this;
                t->side = 3;
                const Entity* m = g.cam.obj;
                t->dir = (m ? m->x : kUndef) + 7 >= x + 10 ? 4 : -4;
                Torpedo* raw = g.spawn(std::move(t));
                raw->depth = g.getNextLowestDepth(0);
                held_ = raw;
            }
        } else {
            target = jump + 30;
            if (++timer == 20) {
                action = 3;
                if (Entity* t = held_.get()) t->carrier = nullptr;
                held_ = nullptr;
            } else if (timer > 40) {
                phase_ = 0;
                timer = -50;
            }
        }
        if (y > target) vit = -2;
        else if (y < target) vit = 2;
        moveX = spd;
        moveY = vit;
        if (Entity* t = held_.get()) {
            t->moveX = spd;
            t->moveY = vit;
        }
    }

    void collide() override {}

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action;
    }

private:
    Ref<> held_;   // Carrier: the torpedo being lowered
    int phase_ = 0; // Frame
};

// ---------------------------------------------------------------------------
// tyle351: swims at dir with a 16-frame bob. _type 11, no tile collision.
// ---------------------------------------------------------------------------
class Fish final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle351");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = -2;
        }
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        spd = dir;
        lr = asInt(spd / 2);
        slope = 0;
        type = 11;
        jump = 5;
        action = 0;
        j_ = -1;
        frame = action + 3 + lr;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 318;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            action += 3;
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
            respawnLater(351);
            return;
        }
        static constexpr std::array<int, 16> kBob{-1, 0, -1, 0, -1, 0, -1, 0, 1, 0, 1, 0, 1, 0, 1, 0};
        j_ = (j_ + 1) % 16;
        vit = kBob[j_];
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        frame = 3 + action + lr;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        if (obj.type == 1) {
            hurtMario(obj);
        } else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) {
            obj.die(1);
            game().addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
    }

private:
    int j_ = -1;
};

// ---------------------------------------------------------------------------
// tyle348: crawls clockwise or counter-clockwise around blocks, 4 px a frame.
// action 2..5 is the side it is moving along; the tile handlers stopping spd
// or vit tell it to turn a corner. Current_mode starts at 51 and never follows
// Mode. tyle334 is the slower (2 px) one a big Mario can stomp.
// ---------------------------------------------------------------------------
class Spark final : public Actor {
public:
    Spark(Game& g, bool slow) : Actor{g}, slow_{slow}, s_{slow ? 2.0 : 4.0} {}

    void init() override
    {
        Game& g = game();
        setClip(slow_ ? "tyle334" : "tyle348");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 0;
            vit = 0;
            lr = 0;
        }
        modeAi = slow_ ? 0 : spawnX % 2 != 0 ? 4 : 0;
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 51;
        mode = 0;
        spd = -s_;
        slope = 0;
        type = slow_ ? 5 : 11;
        jump = 5;
        action = 2;
        anim_ = 0;
        frame = look();
    }

    bool eated(Entity& eater) override
    {
        if (!slow_) return false; // tyle348 has no Eated()
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 318;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType > 4) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = spd > 0 ? 2 : -2;
            vit = -10;
            action = 10;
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
            respawnLater(slow_ ? 334 : 348);
            return;
        }
        lr = 0;
        if (!slow_) anim_ = (anim_ + 1) % 4;
        // Each side: the axis that stopped means a wall ahead (turn inward);
        // otherwise keep pressing against the block and, once that axis
        // finds nothing, wrap around the corner.
        if (action == 2) {
            if (spd == 0) {
                action = 5;
                vit = -s_;
            } else {
                if (vit == s_) {
                    spd = 0;
                    vit = s_;
                    action = 3;
                    lr = 4;
                }
                vit = s_;
            }
        } else if (action == 3) {
            if (vit == 0) {
                action = 2;
                spd = -s_;
            } else {
                if (spd == s_) {
                    spd = s_;
                    vit = 0;
                    action = 4;
                    lr = 4;
                }
                spd = s_;
            }
        } else if (action == 4) {
            if (spd == 0) {
                action = 3;
                vit = s_;
                spd = 0;
            } else {
                if (vit == -s_) {
                    spd = 0;
                    vit = -s_;
                    action = 5;
                    lr = 4;
                }
                vit = -s_;
            }
        } else if (action == 5) {
            if (vit == 0) {
                action = 4;
                spd = s_;
            } else {
                if (spd == -s_) {
                    spd = -s_;
                    vit = 0;
                    action = 2;
                    lr = 4;
                }
                spd = -s_;
            }
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    // Moving vertically (3, 5) it probes floor and ceiling first, at its
    // current x, then the walls at the new y; otherwise the standard order.
    void checkCol(Layer* L) override
    {
        if (!(action == 3 || action == 5)) {
            probeBox(L);
            return;
        }
        layerId = L;
        if (!L) return;
        using H = TileHandlers;
        double ly = y - L->posY - L->vit;
        double lx = x - L->posX - L->spd;
        tileCall(L, asInt((ly + moveY) / T), asInt((lx + 10) / T), &H::upM);
        tileCall(L, asInt((ly + moveY) / T), asInt((lx + 19) / T), &H::up);
        tileCall(L, asInt((ly + moveY) / T), asInt(lx / T), &H::up);
        ly = y + (h - 1) - L->posY - L->vit;
        tileCall(L, asInt((ly + moveY) / T), asInt((lx + 10) / T), &H::downM);
        tileCall(L, asInt((ly + moveY) / T), asInt(lx / T), &H::down);
        tileCall(L, asInt((ly + moveY) / T), asInt((lx + 19) / T), &H::down);
        ly = y + moveY - L->posY;
        lx = x - L->posX - L->spd;
        tileCall(L, asInt(ly / T), asInt((lx + moveX) / T), &H::right);
        tileCall(L, asInt((ly + (h - 1)) / T), asInt((lx + moveX) / T), &H::right);
        ly = y + moveY - L->posY;
        lx = x - L->posX - L->spd;
        tileCall(L, asInt(ly / T), asInt((lx + moveX + 19) / T), &H::left);
        tileCall(L, asInt((ly + (h - 1)) / T), asInt((lx + moveX + 19) / T), &H::left);
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = look();
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (slow_ && obj.y + obj.h <= y) {
                if (obj.vit >= 0) {
                    if (g.state.marioSuit < 5) {
                        if (obj.invincible != 2 && obj.slide == 0) obj.die(1);
                        else die(1);
                    } else {
                        obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                        obj.vit = stompVit();
                        g.addPoint(100, true, false, true, x - 2, y - 10);
                        die(4);
                    }
                }
            } else if (slow_) {
                if (obj.invincible != 2 && obj.slide == 0) obj.die(1);
                else die(1);
            } else {
                hurtMario(obj);
            }
        } else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) {
            if (slow_) {
                obj.die(1);
                g.addPoint(100, true, true, true, x - 2, y - 10);
                die(2);
            } else {
                obj.die(4);
            }
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = look();
    }

private:
    int look() const { return slow_ ? action : anim_ + 2 + modeAi; }

    bool slow_;
    double s_; // speed
    int anim_ = 0; // Frame
};

// ---------------------------------------------------------------------------
// tyle331: Swooper. Hangs (action 2) until Mario is within 120px, then
// swoops: speeds up along the Movement table and dives along Movement_y,
// whose index wraps from 42 back to 34 (j - int(j / 42) * 8). No tile
// collision.
// ---------------------------------------------------------------------------
class Swooper final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle331");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 0;
            vit = 0;
            lr = -1;
        }
        w = 20;
        h = 20;
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = 0;
        slope = 0;
        type = 5;
        jump = asInt(y + 120);
        action = 2;
        j_ = 0;
        i_ = 0;
        frame = action;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 318;
        frame = action;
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
            action = 4;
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
            respawnLater(331);
            return;
        }
        if (action == 2) {
            const Entity* m = g.cam.obj;
            const double d = (m ? m->x : kUndef) + 7 - (x + 10);
            if (d * d < 14400) {
                g.sound("bat");
                action = 3;
                vit = 4;
                lr = d <= 0 ? -1 : 1;
            }
        } else {
            static constexpr std::array<int, 23> kSpeed{0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 4};
            static constexpr std::array<int, 42> kDive{4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
                                              4, 4, 4, 4, 4, 4, 4, 4, 4, 3, 2, 1, 0, -1, 0, -1, 0, 1, 0, 1, 0};
            if (++i_ < 23) spd = kSpeed[i_] * lr;
            ++j_;
            j_ -= j_ / 42 * 8;
            vit = kDive[j_];
        }
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
    }

    void collide() override {}

    void deadAct() override
    {
        if (fallDead()) return;
        frame = 4;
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
                    obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                    obj.vit = stompVit();
                    if (g.state.marioSuit < 5) {
                        hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                        die(6);
                    } else {
                        g.addPoint(100, true, true, true, x - 2, y - 10);
                        die(4);
                    }
                }
            } else {
                hurtMario(obj);
            }
        } else if (shellHit(obj, dx)) {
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
        frame = action;
    }

private:
    int i_ = 0;
    int j_ = 0;
};

// ---------------------------------------------------------------------------
// tyle366: 40x40. In water (Current_mode > 24) it homes in on Mario
// (action 4) or drifts at dir (action 0); out of water it falls. A big Mario
// form can stomp off it but not hurt it.
// ---------------------------------------------------------------------------
class BigFish final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle366");
        g.pushProcess(*this);
        claimSpawn();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        mode = 0;
        currentMode = 0;
        y += 20;
        w = 40;
        h = 40;
        vit = 0;
        spd = 0;
        timer = 0;
        action = spawnX % 2 != 0 ? 4 : 0;
        side_ = 0;
        anim_ = 0;
        lr = -1;
        const Entity* m = g.cam.obj;
        dir = (m ? m->x : kUndef) + 7 >= x + 10 ? 2 : -2;
        i_ = 0;
        frame = action + 3 + lr;
    }

    bool die(int dieType) override
    {
        if (dieType == 1) {
            game().addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            vit = -10;
            anim_ = 0;
            step();
            becomeDead();
            currentMode = 0;
        }
        return false;
    }

    void getOutOfWater(int px, int /*py*/) override
    {
        if (jump == 0) return;
        const Layer* L = layerId;
        if (!L) return;
        const int row = asInt((y + moveY - L->posY - L->vit) / T);
        const double surface = row * T + 20 + L->posY + L->vit;
        if (L->mapAt(row, px) == kColWater) {
            mode += 25;
        } else if (y >= surface - L->vit) {
            i_ = -1;
            side_ = 1;
            vit = 0;
            moveY = surface - y;
            mode += 25;
        }
    }

protected:
    void act() override
    {
        Game& g = game();
        if (!nearCamera(20, 7, 96100, 61000)) {
            g.level()->setGraph(spawnY, spawnX, 366);
            vanish();
            return;
        }
        mode = g.level()->defaultMode + 1;
        if (action == 0) {
            anim_ = (anim_ + 1) % 16;
            if (currentMode > 24) {
                if (side_ == 1) {
                    static constexpr std::array<int, 12> kSurface{0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, -1};
                    if (++i_ < 12) {
                        vit = kSurface[i_];
                    } else {
                        side_ = 0;
                        vit = -2;
                    }
                } else if (vit > -2) {
                    --vit;
                }
            } else if (vit < 8) {
                vit += 2;
            }
            if (spd < dir) ++spd;
            else if (spd > dir) --spd;
        } else {
            anim_ = (anim_ + 4) % 16;
            const Entity* m = g.cam.obj;
            dir = (m ? m->x : kUndef) + 7 >= x + 10 ? 3 : -3;
            i_ = (i_ + 1) % 2;
            if (currentMode > 24) {
                lr = asInt(dir / 3);
                if (spd < dir) spd += i_;
                else if (spd > dir) spd += -i_;
                double target = 0;
                const double dy = y + 10 - (m ? m->y + m->h / 2 : kUndef);
                if (dy * dy > 400) target = dy >= 0 ? -2 : 2;
                if (vit < target) vit += i_;
                else if (vit > target) vit += -i_;
            } else if (vit < 8) {
                vit += 2;
            }
        }
        moveX = spd;
        moveY = vit;
        jump = 5;
        slope = 0;
    }

    // Only the water: the surface (map 35) at its top-middle puts it in
    // water; at its bottom-middle, while out of water, Get_out_of_water.
    void checkCol(Layer* L) override
    {
        layerId = L;
        if (!L) return;
        double ly = y - L->posY - L->vit;
        const double lx = x + moveX - L->posX - L->spd;
        int px = asInt((lx + 20) / T);
        int py = asInt((ly + moveY) / T);
        if (L->mapAt(py, px) == kColWater && mode < 25) mode += 25;
        ly = y + (h - 1) - L->posY - L->vit;
        px = asInt((lx + 20) / T);
        py = asInt((ly + moveY) / T);
        if (L->mapAt(py, px) == kColWater && mode < 25) getOutOfWater(px, py);
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + lr + 3;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 20, 20, 20, 20, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (obj.y + obj.h <= y) {
                if (obj.vit >= 0) {
                    if (g.state.marioSuit < 5) {
                        hurtMario(obj);
                    } else {
                        obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                        obj.vit = stompVit();
                        hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                        g.sound("hit_type2");
                    }
                }
            } else {
                hurtMario(obj);
            }
        } else if (shellHit(obj, dx)) {
        } else if (obj.type == 4) {
            obj.die(4);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + lr + 3 + anim_ / 8;
        if (currentMode != mode) currentMode = mode;
    }

private:
    int side_ = 0;
    int anim_ = 0; // Frame
    int i_ = 0;
};

// ---------------------------------------------------------------------------
// tyle318: Monty Mole. Pops out (lr = 0, vit = -18) and, once landed, runs
// at Mario, accelerating every other frame. Off screen it becomes graph 308
// (as in the original).
// ---------------------------------------------------------------------------
class Mole final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle318");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 0;
            vit = 0;
            lr = -1;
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
        action = 0;
        i_ = 0;
        frame = action + 3 + lr;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 318;
        frame = 6;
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
            action = 9;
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
            respawnLater(308);
            return;
        }
        mode = g.level()->defaultMode + 1;
        action = 0;
        if (lr != 0) {
            const Entity* m = g.cam.obj;
            dir = (m ? m->x : kUndef) + 7 >= x + 10 ? 5 : -5;
            lr = asInt(dir / 5);
            i_ = (i_ + 1) % 2;
            if (spd < dir) spd += i_;
            else if (spd > dir) spd += -i_;
        } else {
            action = 3;
            if (jump == 0) {
                action = 0;
                lr = -1;
            }
        }
        if (vit < 10) vit += 2;
        moveX = spd + (layer ? layer->spd : 0);
        moveY = vit + (layer ? layer->vit : 0);
        jump = 5;
        slope = 0;
    }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = 9 + lr;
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
                    obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                    obj.vit = stompVit();
                    if (g.state.marioSuit < 5) {
                        hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                        die(6);
                    } else {
                        g.addPoint(100, true, false, true, x - 2, y - 10);
                        die(4);
                    }
                }
            } else if (obj.invincible != 2 && obj.slide == 0) {
                obj.die(1);
            } else {
                die(1);
            }
        } else if (shellHit(obj, dx)) {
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
        frame = action + 3 + lr;
        if (currentMode != mode) currentMode = mode;
    }

private:
    int i_ = 0;
};

// tyle319 (in the ground: leaves a hole, graph 3) / tyle320 (in a wall,
// shaking): once Mario is within 100px, waits 30 frames and lets a mole out.
// The "Explode3" clip they attach does not exist (the linkage is "explode3").
// Neither ever leaves the process list on its own.
class MoleHole final : public Actor {
public:
    MoleHole(Game& g, bool ground) : Actor{g}, ground_{ground} {}

    void init() override
    {
        Game& g = game();
        setClip(ground_ ? "tyle319" : "tyle320");
        g.pushProcess(*this);
        spawnX = asInt(x / T);
        spawnY = asInt(y / T);
        g.level()->setGraph(spawnY, spawnX, ground_ ? 12 : 0);
        g.swapToTop(*this);
        vit = 0;
        action = 0;
        anim_ = 0;
        timer = 0;
        frame = 1;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (action == 0) {
            const Entity* m = g.cam.obj;
            const double d = (m ? m->x : kUndef) + 7 - (x + 10);
            if (d * d < 10000) {
                action = 1;
                if (ground_) frame = 2;
            }
            return;
        }
        if (!ground_) {
            anim_ = (anim_ + 1) % 8;
            frame = anim_ / 4 + 2;
        }
        if (++timer != 30) return;
        if (ground_) {
            frame = 3;
            g.level()->setGraph(spawnY, spawnX, 3);
        }
        auto mole = makeObject(g, 318, true);
        mole->x = x;
        mole->y = y;
        mole->lr = 0;
        mole->vit = -18;
        g.spawn(std::move(mole));
        Layer* L = parent ? parent : g.level();
        const int px = spawnX;
        const int py = spawnY;
        const bool hole = ground_ && g.checkIfInScreen(*L, px, py);
        g.sound("mole_out");
        vanish();
        if (hole) g.attachTile(*L, py, px); // Tyle3 at the tile's depth
    }

    void collide() override {}

private:
    bool ground_;
    int anim_ = 0; // Frame
};

// ---------------------------------------------------------------------------
// tyle371: runs once when streamed in. Clears its cell, takes the graphic
// of the cell on its left (attaching that tile clip in its place) and the
// collision id of the cell above plus one.
// ---------------------------------------------------------------------------
class TileExtender final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle371");
        Layer* L = parent ? parent : g.level();
        const int px = asInt(x / T);
        const int py = asInt(y / T);
        L->setTile(py, px, 0, 0);
        const int left = L->graphAt(py, px - 1);
        if (left != kUndefinedTile) L->setGraph(py, px, left);
        const int above = L->mapAt(py - 1, px);
        if (above != kUndefinedTile) L->setMap(py, px, above + 1);
        // this.removeMovieClip() comes last in the script, but the clip
        // attached at this depth already replaced it.
        g.removeClip(*this);
        if (left != kUndefinedTile) g.attachTile(*L, py, px);
    }
};

} // namespace

std::unique_ptr<Actor> makeCritter(Game& game, int graph)
{
    switch (graph) {
    case 338: return std::make_unique<Torpedo>(game);
    case 369: return std::make_unique<TorpedoLauncher>(game);
    case 351: return std::make_unique<Fish>(game);
    case 348: return std::make_unique<Spark>(game, false);
    case 334: return std::make_unique<Spark>(game, true);
    case 331: return std::make_unique<Swooper>(game);
    case 366: return std::make_unique<BigFish>(game);
    case 371: return std::make_unique<TileExtender>(game);
    case 318: return std::make_unique<Mole>(game);
    case 319: return std::make_unique<MoleHole>(game, true);
    case 320: return std::make_unique<MoleHole>(game, false);
    default: return nullptr;
    }
}

} // namespace smf2
