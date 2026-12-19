// The Koopa family: tyle308/309 (green/red Koopa Troopa), tyle314/315
// (green/red hopping Parakoopa), tyle316/317 (Parakoopas flying up and down /
// left and right), tyle307/301 (green/red shell), tyle312/313 (green/red
// Koopa without its shell), and tyle311 (Goomba).
//
// Each pair of scripts is a copy with a few differences, listed per class.
// Red Koopas turn at ledges (see Actor::probeBox).
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"

#include <array>

namespace smf2 {

namespace {

// Flight tables of the flying Parakoopas (Movement_x / Movement_y): 150
// frames of a slow sine-like swing, and a 16-frame bob.
constexpr std::array<int, 150> kParaSwing = [] {
    std::array<int, 150> a{};
    for (int k = 0; k < 150; ++k) {
        int v;
        if (k < 4) v = -1;
        else if (k < 70) v = -2;
        else if (k < 74) v = -1;
        else if (k == 74) v = 0;
        else if (k < 79) v = 1;
        else if (k < 145) v = 2;
        else if (k < 149) v = 1;
        else v = 0;
        a[static_cast<size_t>(k)] = v;
    }
    return a;
}();
constexpr std::array<int, 16> kParaBob = {-1, 0, -1, 0, -1, 0, -1, 0, 1, 0, 1, 0, 1, 0, 1, 0};

// tyle308/309 Koopas and the tyle314-317 Parakoopas (same script, with the
// movement and what is left after a stomp changed).
class Koopa final : public Actor {
public:
    Koopa(Game& g, int graph) : Actor{g}, graph_{graph}, red_{graph == 309 || graph == 315 || graph == 317} {}

    void init() override
    {
        Game& g = game();
        static constexpr std::array<std::string_view, 10> kClips{"tyle308", "tyle309", "", "", "", "", "tyle314",
                                                                 "tyle315", "tyle316", "tyle317"};
        setClip(kClips[static_cast<size_t>(graph_ - 308)]);
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            if (graph_ != 316) dir = -2;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        if (graph_ == 316) {
            spd = 0;
            lr = -1;
            dir = 0;
        } else {
            lr = asInt((spd = dir) / 2);
        }
        slope = 0;
        type = 5;
        jump = 5;
        flip_ = 0;
        action = 0;
        frame = action + 3 + lr;
        i_ = -1;
        j_ = -1;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 300;
        eater.holdingType = red_ ? 5 : 3;
        eater.holdingId = graph_ == 309 ? 301 : 307; // the red Parakoopas keep 307
        frame = 9 + lr;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType == 5) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            lr = 0;
            vit = -10;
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
        if (nearCamera()) {
            mode = game().level()->defaultMode + 1;
            action = 0;
            bool turn;
            if (graph_ == 316) {
                i_ = (i_ + 1) % 150;
                vit = kParaSwing[static_cast<size_t>(i_)];
                turn = vit == 0;
            } else if (graph_ == 317) {
                i_ = (i_ + 1) % 150;
                j_ = (j_ + 1) % 16;
                spd = dir = kParaSwing[static_cast<size_t>(i_)];
                vit = kParaBob[static_cast<size_t>(j_)];
                turn = spd == 0;
            } else {
                turn = spd != dir;
                if (turn) spd = dir *= -1;
            }
            if (turn) {
                lr *= -1;
                if (flip_ == 0) flip_ = 4;
            }
            if (flip_ > 0) {
                --flip_;
                action = 3;
            }
            if (graph_ < 316) {
                if (graph_ >= 314 && jump == 0) vit = -14; // hop
                if (vit < 10) vit += 2;
            }
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            jump = 5;
            slope = 0;
        } else {
            respawnLater(graph_);
        }
    }

    void deadAct() override
    {
        if (!fallDead()) frame = 9;
    }

    void checkCol(Layer* L) override { probeBox(L, graph_ == 309); }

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
                        if (graph_ < 310) {
                            if (Actor* shell = attachObject(red_ ? 301 : 307, x + moveX, y + moveY)) {
                                shell->dir = 0;
                            }
                            if (Actor* naked = attachObject(red_ ? 313 : 312, x + moveX, y + moveY)) {
                                naked->dir = dx <= 0 ? -10 : 10;
                                naked->slide = 1;
                            }
                        } else if (Actor* k = attachObject(red_ ? 309 : 308, x + moveX, y + moveY)) {
                            k->dir = graph_ < 316 ? dir : lr * 2; // loses its wings
                        }
                        hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                        g.addPoint(100, true, true, true, x - 2, y - 10);
                        vanish();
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
        } else if (obj.type < 10) {
            if ((dx < 0 && spd > 0) || (dx > 0 && spd < 0)) spd = 0;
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
    int graph_;
    bool red_;
    int flip_ = 0;
    int i_ = -1; // flight table positions
    int j_ = -1;
};

// tyle307 (green) / Tyle301 (red). _type 2; dir 0 = resting, +-8 = kicked.
// Side is 3 once flipped over.
class Shell final : public Actor {
public:
    Shell(Game& g, int kind) : Actor{g}, red_{kind == 1}, buzzy_{kind == 2} {}

    void init() override
    {
        Game& g = game();
        setClip(buzzy_ ? "tyle328" : red_ ? "Tyle301" : "tyle307");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = 0;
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
        lr = asInt(spd / 8);
        slope = 0;
        side_ = 0;
        type = buzzy_ ? (dir != 0 ? 2 : 3) : 2;
        jump = 5;
        frame = 2;
    }

    // Move(frame_id): carried by Mario.
    void heldMove(int frameId) override
    {
        carriedMove(frameId, true);
        if (buzzy_ && !carrier && dir != 0) type = 2; // tyle328 sets _type on kicks
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 300;
        eater.holdingType = red_ ? 5 : 3;
        eater.holdingId = buzzy_ ? 328 : red_ ? 301 : 307;
        frame = 3 + side_;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 7) {
            spd = dir = lr * 8;
            hitStar(x + (lr >= 0 ? 10 : -10), y);
            if (buzzy_) type = 2;
        } else if (dieType == 6 && !buzzy_) {
            // A Koopa without its shell jumped back in.
            if (Actor* k = attachObject(red_ ? 309 : 308, x, y)) k->dir = dir;
            vanish();
        } else if (dieType == 5) {
            side_ = 3;
            dir = spd = 0;
            lr = 0;
            vit = -10;
        } else if (dieType == 4) {
            explode(x + 10 + moveX - 30, y + 10 + moveY - 17);
            vanish();
        } else if (dieType == 2) {
            spawnCoin(g, x + 10 + moveX - (red_ ? 7 : 10), y + 10 + moveY - 10);
            vanish();
        } else {
            spd = lr > 0 ? 2 : -2;
            lr = 0;
            side_ = 3;
            vit = -10;
            if (dieType != 3) {
                if (!carrier) g.addPoint(100, true, true, true, x - 2, y - 10);
                step();
            }
            becomeDead();
        }
        if (Entity* c = carrier.get()) {
            c->holding = nullptr;
            carrier = nullptr;
        }
        currentMode = 0;
        return false;
    }

protected:
    void act() override
    {
        if (carrier) return;
        if (nearCamera()) {
            mode = game().level()->defaultMode + 1;
            if (spd != dir) {
                game().sound("top_hit");
                spd = dir *= -1;
                lr *= -1;
            }
            if (vit < 10) vit += 2;
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            jump = 5;
            slope = 0;
        } else {
            respawnLater(buzzy_ ? 328 : red_ ? 301 : 307);
        }
    }

    void collide() override
    {
        if (!carrier) standardLevelCol();
    }

    void deadAct() override
    {
        if (!fallDead()) frame = 6;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (obj.type == 1) {
            if (carrier) return;
            if (dir == 0) {
                if (obj.y + obj.h <= y) {
                    if (obj.vit >= 0) {
                        obj.moveY = y + (buzzy_ ? moveY : 0) + 5 - (obj.y + obj.h);
                        obj.vit = stompVit();
                        if (g.state.marioSuit < 5) {
                            lr = asInt((dir = spd = dx <= 0 ? -8 : 8) / 8);
                            if (buzzy_) type = 2;
                            g.sound("hit1");
                        } else {
                            g.addPoint(100, true, !red_ && !buzzy_, true, x - 2, y - 10);
                            die(4);
                        }
                    }
                } else if (obj.getObject()) {
                    obj.holding = this;
                    vit = 0;
                    spd = 0;
                    lr = 0;
                    moveX = 0;
                    moveY = 0;
                } else if (jump == 0) {
                    obj.action = 90;
                    lr = asInt((dir = spd = dx <= 0 ? -8 : 8) / 8);
                    g.sound("hit1");
                    if (buzzy_) type = 2;
                }
            } else if (obj.y + obj.h <= y) {
                obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                obj.vit = stompVit();
                if (g.state.marioSuit < 5) {
                    if (buzzy_) type = 3;
                    dir = spd = 0;
                    lr = 0;
                    g.sound("hit1");
                } else {
                    g.addPoint(100, true, !buzzy_, true, x - 2, y - 10);
                    die(4);
                }
                hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
            } else {
                const double cx = x + 10 - (obj.x + obj.w / 2);
                if ((cx > 0 && spd < 0) || (cx < 0 && spd > 0)) {
                    if (obj.invincible != 2) obj.die(1);
                    else die(1);
                }
            }
        } else if (obj.type < 4) {
            if (carrier) return;
            if (dir == 0 && !obj.carrier && obj.type == 2) {
                lr = dx <= 0 ? -1 : 1;
                hitStar(x + moveX + w / 2 - 10, obj.y + obj.moveY + obj.h / 2 - 10);
                die(1);
            } else if (obj.dir != 0 || obj.carrier) {
                lr = dx <= 0 ? -1 : 1;
                obj.lr = -lr;
                if (red_) {
                    die(1);
                    obj.die(1);
                } else {
                    obj.die(1);
                    die(1);
                }
            }
        } else if (obj.type == 4) {
            obj.die(4);
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = 3 + lr + side_;
        if (currentMode != mode) currentMode = mode;
    }

private:
    bool red_;
    bool buzzy_;
    int side_ = 0;
};

// tyle329: Buzzy Beetle. Stomping it swaps in a resting tyle328 shell; off
// screen it respawns as the shell (graph 328), as in the original.
class Buzzy final : public Actor {
public:
    explicit Buzzy(Game& g) : Actor{g} {}

    void init() override
    {
        Game& g = game();
        setClip("tyle329");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = -2;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        vit = 0;
        lr = asInt((spd = dir) / 2);
        slope = 0;
        type = 5;
        jump = 5;
        action = 0;
        frame = action + 3 + lr;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 300;
        eater.holdingType = 3;
        eater.holdingId = 328;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType == 5) {
            g.addPoint(100, true, true, true, x - 2, y - 10);
            spd = lr > 0 ? 2 : -2;
            lr = 0;
            vit = -10;
            action = 3;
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
        if (nearCamera()) {
            mode = game().level()->defaultMode + 1;
            action = 0;
            if (spd != dir) {
                spd = dir *= -1;
                lr *= -1;
            }
            if (vit < 10) vit += 2;
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            jump = 5;
            slope = 0;
        } else {
            respawnLater(328);
        }
    }

    void collide() override { standardLevelCol(); }

    void deadAct() override
    {
        if (fallDead()) return;
        frame = action + 3 + lr;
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
                        if (Actor* s = attachObject(328, x + moveX, y + moveY)) s->dir = 0;
                        hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                        g.addPoint(100, true, true, true, x - 2, y - 10);
                        vanish();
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
        } else if (obj.type < 10) {
            if ((dx < 0 && spd > 0) || (dx > 0 && spd < 0)) spd = 0;
        }
    }

    void step() override
    {
        x += moveX;
        y += moveY;
        frame = action + 3 + lr;
        if (currentMode != mode) currentMode = mode;
    }
};

// tyle312 (green) / tyle313 (red): a Koopa knocked out of its shell. It
// slides (slide = 1) after being stomped out, then walks; it jumps back into
// a resting shell it walks into.
class NakedKoopa final : public Actor {
public:
    NakedKoopa(Game& g, bool red) : Actor{g}, red_{red} {}

    void init() override
    {
        Game& g = game();
        setClip(red_ ? "tyle313" : "tyle312");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = -2;
            slide = 0;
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
        lr = spd >= 0 ? 1 : -1;
        slope = 0;
        type = 5;
        jump = 5;
        timer = 0;
        deadType_ = 0;
        frame = 2;
    }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = red_ ? 313 : 312;
        frame = 6 + lr;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 1 || dieType == 5) {
            if (!red_) g.addPoint(100, true, true, true, x - 2, y - 10);
            if (deadType_ == 0) {
                spd = lr > 0 ? 2 : -2;
                vit = -10;
                action = 6;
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
        if (nearCamera()) {
            mode = game().level()->defaultMode + 1;
            action = 0;
            if (slide == 0) {
                if (spd != dir) {
                    spd = dir *= -1;
                    lr *= -1;
                }
            } else {
                action = 9;
                if (spd != 0) {
                    const double target = jump == 0 ? slope : spd;
                    if (spd < target) ++spd;
                    else if (spd > target) --spd;
                } else if (++timer == 60) {
                    lr *= -1;
                    action = 0;
                    vit = -8;
                    spd = dir = lr >= 0 ? 2 : -2;
                    slide = 0;
                    timer = 0;
                }
            }
            if (vit < 10) vit += 2;
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            jump = 5;
            slope = 0;
        } else {
            respawnLater(red_ ? 313 : 312);
        }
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

    void checkCol(Layer* L) override { probeBox(L, red_ && slide == 0); } // no ledge stop while sliding

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        auto points = [&] { g.addPoint(100, true, true, true, x - 2, y - 10); };
        if (obj.type == 1) {
            if (obj.y + obj.h <= y) {
                if (obj.vit >= 0) {
                    obj.moveY = y + 5 - (obj.y + obj.h);
                    obj.vit = stompVit();
                    if (g.state.marioSuit < 5) {
                        deadType_ = 1;
                        timer = 0;
                        if (red_) {
                            die(1);
                            hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                            points();
                        } else {
                            hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                            die(1);
                        }
                    } else {
                        g.addPoint(100, true, false, true, x - 2, y - 10);
                        die(4);
                    }
                }
            } else if (slide == 0) {
                if (obj.invincible != 2 && obj.slide == 0) {
                    obj.die(1);
                } else {
                    if (red_) points();
                    die(1);
                }
            } else if (spd == 0) {
                if (red_) points();
                die(1);
            }
        } else if (obj.type < 4 && (obj.dir != 0 || obj.carrier)) {
            lr = dx <= 0 ? -1 : 1;
            if (obj.carrier || obj.type == 3) {
                obj.lr = -lr;
                obj.die(1);
            }
            hitStar(x + moveX + w / 2 - 10, obj.y + obj.moveY + obj.h / 2 - 10);
            if (red_) points();
            die(1);
        } else if (obj.type == 2) {
            // A resting shell (kicked ones were handled above).
            if (slide == 0 && obj.jump == 0) {
                const double cx = x + 10 - (obj.x + obj.w / 2);
                if (cx * cx < 16) {
                    obj.dir = dir;
                    obj.die(6);
                    vanish();
                } else if (jump == 0) {
                    if (cx * cx < 324) vit = -8;
                }
            }
        } else if (obj.type == 4) {
            obj.die(1);
            g.addPoint(100, true, true, true, x - 2, y - 10);
            die(2);
        } else if (obj.type < 10) {
            if (slide == 0) {
                if ((dx < 0 && spd > 0) || (dx > 0 && spd < 0)) spd = 0;
            }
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
    bool red_;
    int deadType_ = 0; // Dead_type: 1 = stomped (stays flat for 30 frames)
};


// tyle311: Goomba. Stomping flips it over (_type 3) for 100 frames; then it
// can be kicked or carried like a shell, until it gets back up.
class Goomba final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle311");
        g.pushProcess(*this);
        if (!generated) {
            claimSpawn();
            dir = -2;
            vit = 0;
        }
        w = 20;
        h = 20;
        setBoxProbes();
        defaultLayer = g.level()->defaultLayer;
        layer = defaultLayer;
        currentMode = 0;
        mode = 0;
        spd = dir;
        lr = asInt(spd / 2);
        slope = 0;
        side_ = 0;
        type = 5;
        jump = 5;
        timer = 100;
        frame = 2;
    }

    void heldMove(int frameId) override { carriedMove(frameId, false); }

    bool eated(Entity& eater) override
    {
        eater.holding = this;
        eater.holdingDelay = 6;
        eater.holdingType = 1;
        eater.holdingId = 311;
        frame = 6 + lr + side_;
        depth = eater.depth - 1;
        game().removeProcess(*this);
        return true;
    }

    bool die(int dieType) override
    {
        Game& g = game();
        if (dieType == 7) {
            spd = dir = lr * 8;
            vit = -6;
            hitStar(x + (lr >= 0 ? 10 : -10), y);
        } else if (dieType == 5) {
            side_ = 6;
            type = 3;
            dir = spd = 0;
            vit = -10;
        } else if (dieType == 4) {
            explode(x + 10 + moveX - 30, y + 10 + moveY - 17);
            vanish();
        } else if (dieType == 2) {
            spawnCoin(g, x + 10 + moveX - 10, y + 10 + moveY - 10);
            vanish();
        } else {
            spd = lr > 0 ? 2 : -2;
            side_ = 6;
            vit = -10;
            if (dieType != 3) {
                if (!carrier && dieType != 1) g.addPoint(100, true, true, true, x - 2, y - 10);
                step();
            }
            becomeDead();
        }
        if (Entity* c = carrier.get()) {
            c->holding = nullptr;
            carrier = nullptr;
        }
        currentMode = 0;
        return false;
    }

protected:
    void act() override
    {
        if (carrier) return;
        if (nearCamera()) {
            mode = game().level()->defaultMode + 1;
            if (type != 3) {
                if (spd != dir) {
                    spd = dir *= -1;
                    lr *= -1;
                }
            } else {
                if (spd != dir) spd = dir *= -1;
                if (jump == 0) {
                    if (spd > 0) --spd;
                    else if (spd < 0) ++spd;
                }
                dir = spd;
                if (--timer == 0) { // gets back up
                    timer = 100;
                    side_ = 0;
                    type = 5;
                    spd = dir = lr * 2;
                }
            }
            if (vit < 10) vit += 2;
            moveX = spd + (layer ? layer->spd : 0);
            moveY = vit + (layer ? layer->vit : 0);
            jump = 5;
            slope = 0;
        } else {
            respawnLater(311);
        }
    }

    void collide() override
    {
        if (!carrier) standardLevelCol();
    }

    void deadAct() override
    {
        if (!fallDead()) frame = 3 + lr + side_;
    }

    void touch(Entity& obj) override
    {
        double dx = 0;
        if (!overlaps(obj, 10, 10, 10, 10, &dx)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (type != 3) {
            if (obj.type == 1) {
                if (obj.y + obj.h <= y) {
                    if (obj.vit >= 0) {
                        obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                        obj.vit = stompVit();
                        if (g.state.marioSuit < 5) {
                            type = 3;
                            side_ = 6;
                            dir = spd = 0;
                            hitStar(obj.x + obj.moveX + obj.w / 2 - 10, y + moveY - 10);
                            g.sound("hit1");
                        } else {
                            g.addPoint(100, true, false, true, x - 2, y - 10);
                            die(4);
                        }
                    }
                } else if (obj.invincible != 2 && obj.slide == 0) {
                    obj.die(1);
                } else {
                    die(0);
                }
            } else if (obj.type < 4 && (obj.dir != 0 || obj.carrier)) {
                lr = dx <= 0 ? -1 : 1;
                if (obj.carrier || obj.type == 3) {
                    obj.lr = -lr;
                    obj.die(1);
                }
                hitStar(x + moveX + w / 2 - 10, obj.y + obj.moveY + obj.h / 2 - 10);
                die(0);
            } else if (obj.type == 4) {
                obj.die(1);
                g.addPoint(100, true, true, true, x - 2, y - 10);
                die(2);
            } else if (obj.type < 10) {
                if ((dx < 0 && spd > 0) || (dx > 0 && spd < 0)) spd = 0;
            }
        } else if (obj.type == 1) {
            if (carrier) return;
            if (obj.y + obj.h <= y) {
                if (obj.vit >= 0) {
                    obj.moveY = y + moveY + 5 - (obj.y + obj.h);
                    obj.vit = stompVit();
                    if (g.state.marioSuit < 5) {
                        vit = -6;
                        dir = spd = dx <= 0 ? -8 : 8;
                        g.sound("hit1");
                    } else {
                        g.addPoint(100, true, false, true, x - 2, y - 10);
                        die(4);
                    }
                }
            } else if (obj.getObject()) {
                obj.holding = this;
                vit = 0;
                spd = 0;
                dir = 0;
                moveX = 0;
                moveY = 0;
            } else if (jump == 0) {
                vit = -6;
                dir = spd = dx <= 0 ? -8 : 8;
                g.sound("hit1");
            }
        } else if (obj.type < 4) {
            if (carrier) return;
            if (dir == 0 && !obj.carrier && obj.type == 2) {
                lr = dx <= 0 ? -1 : 1;
                die(0);
            } else if (obj.dir != 0 || obj.carrier) {
                lr = dx <= 0 ? -1 : 1;
                obj.lr = -lr;
                die(0);
                obj.die(1);
            }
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
        frame = 3 + lr + side_;
        if (currentMode != mode) currentMode = mode;
    }

private:
    int side_ = 0; // Side: 6 = upside down
};

} // namespace

std::unique_ptr<Actor> makeKoopa(Game& game, int graph)
{
    switch (graph) {
    case 308:
    case 309:
    case 314:
    case 315:
    case 316:
    case 317: return std::make_unique<Koopa>(game, graph);
    case 311: return std::make_unique<Goomba>(game);
    case 307: return std::make_unique<Shell>(game, 0);
    case 301: return std::make_unique<Shell>(game, 1);
    case 328: return std::make_unique<Shell>(game, 2);
    case 329: return std::make_unique<Buzzy>(game);
    case 312: return std::make_unique<NakedKoopa>(game, false);
    case 313: return std::make_unique<NakedKoopa>(game, true);
    default: return nullptr;
    }
}

} // namespace smf2
