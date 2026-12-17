// End-of-level objects:
//   tyle370  Goal gate: the moving tape (Chain_link frame 5) and the front
//            post (frame 6). Touching it walks Mario out and ends the level.
//   tyle375  Midway gate: tape (frame 7) and post (frame 8); sets Mid_Level.
//   tyle376  Keyhole: a carried key (or Yoshi holding one) ends the level
//            through the secret exit.
// The original then fades to the world map (Load_Screen); this port ends the
// level with LevelEnd::Goal and lets the host decide.
#include "Core.h"
#include "Game.h"
#include "Layer.h"
#include "Objects.h"
#include "ObjectsInternal.h"
#include "Yoshi.h"

namespace smf2 {

namespace {

// Obj_list: two Chain_link clips. Writes to a removed one go nowhere.
class Gate : public Actor {
protected:
    using Actor::Actor;

    Prop* addLink(double px, double py, int linkFrame, int atDepth)
    {
        Game& g = game();
        Prop* p = g.spawn(std::make_unique<Prop>(g, "Chain_link"));
        p->depth = atDepth;
        p->x = px;
        p->y = py;
        p->frame = linkFrame;
        return p;
    }
    void removeLink(Ref<>& r)
    {
        if (Entity* e = r.get()) game().removeClip(*e);
        r = nullptr;
    }
    // update(): keep the post in front of Mario.
    void step() override
    {
        Game& g = game();
        Entity* post = post_.get();
        const Entity* m = g.cam.obj;
        if (post && m && post->depth < m->depth) post->depth = g.nextHighestDepth();
    }
    void collide() override {}

    Ref<> tape_; // Obj_list[0]
    Ref<> post_; // Obj_list[1]
};

class GoalGate final : public Gate {
public:
    using Gate::Gate;

    void init() override
    {
        Game& g = game();
        setClip("tyle370");
        g.pushProcess(*this);
        spawnX = asInt(x / T);
        spawnY = asInt(y / T);
        g.level()->setGraph(spawnY, spawnX, 0);
        Prop* tape = addLink(x + 10, y + 130, 5, g.getDepth(0));
        tape_ = tape;
        post_ = addLink(x + 40, y, 6, g.nextHighestDepth());
        timer = 0;
        vit = -4;
        jump = asInt(tape->y + 10);
        modeAi = 0;
        dir = 2;
        frame = 1;
    }

protected:
    static constexpr double T = kTileSize;

    void act() override
    {
        Game& g = game();
        if (modeAi == 0) {
            if (nearCamera(30, 60)) {
                if (Entity* tape = tape_.get()) tape->y += vit;
                if (++timer == 31) {
                    vit *= -1;
                    timer = 0;
                }
            } else {
                g.level()->setGraph(spawnY, spawnX, 370);
                g.removeProcess(*this);
                removeLink(tape_);
                removeLink(post_);
                g.removeClip(*this);
            }
            return;
        }
        Entity* m = g.cam.obj;
        if (timer == 0 && m) g.removeProcess(*m);
        if (m) {
            // Walk Mario out under the gate's control.
            m->slide = 0;
            m->crouch = 0;
            m->lr = 1;
            m->action = 0;
            const double target = (m->x < x + 200 || timer > 140) ? 2 : 0;
            if (m->spd > target) m->spd += -1;
            else if (m->spd < target) m->spd += 1;
            m->jump = 20;
            if (m->vit < 0) {
                m->vit += 2;
                m->jump = 10;
            } else if (m->vit < 10) {
                m->vit += 2;
            }
            m->moveX = m->spd;
            m->moveY = m->vit;
            if (m->y + m->h + m->moveY >= jump) {
                m->moveY = jump - (m->y + m->h);
                m->jump = 0;
                m->vit = 0;
            }
            m->mode = m->currentMode;
            m->update();
        }
        if (timer == 140) g.cam.type = 3;
        if (timer == 160) {
            g.state.midLevel = 0;
            g.effect("Fade_in1", 0, 0);
        }
        if (++timer == 180) {
            g.effect("Fade_out1", 0, 0);
            g.endLevel(LevelEnd::Goal);
        }
    }

    void touch(Entity& obj) override
    {
        if (modeAi != 0 || obj.type != 1) return;
        if (!overlaps(obj, 25, 70, 10, 70)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        removeLink(tape_);
        modeAi = 1;
        timer = 0;
        obj.invincible = 0;
        if (Entity* held = obj.holding.get()) held->die(4);
        obj.crouch = 0;
        obj.currentMode = 10;
        obj.mode = g.level()->defaultMode + g.state.marioSuit;
        g.startMusic(12, false);
    }
};

class MidwayGate final : public Gate {
public:
    using Gate::Gate;

    void init() override
    {
        Game& g = game();
        setClip("tyle375");
        rememberSpawnTile();
        g.level()->setGraph(spawnY, spawnX, 0);
        g.pushProcess(*this);
        tape_ = addLink(x + 6, y + 30, 7, g.getDepth(0));
        post_ = addLink(x + 30, y, 8, g.nextHighestDepth());
        if (g.state.midLevel != g.levelId()) {
            modeAi = 0;
        } else {
            modeAi = 1;
            removeLink(tape_);
        }
        frame = 1;
    }

protected:
    void act() override
    {
        if (nearCamera(20, 30)) return;
        Game& g = game();
        g.level()->setGraph(spawnY, spawnX, 375);
        g.removeProcess(*this);
        removeLink(tape_);
        removeLink(post_);
        g.removeClip(*this);
    }

    void touch(Entity& obj) override
    {
        if (obj.type != 1 || modeAi != 0) return;
        if (!overlaps(obj, 18, 30, 12, 30)) return;
        if (!(obj.currentMode > 0)) return;
        Game& g = game();
        if (g.state.marioSuit == 1 || g.state.marioSuit == 6) {
            obj.mode += 1;
            g.state.marioSuit += 1;
        }
        g.sound("Midway");
        g.state.midLevel = g.levelId();
        modeAi = 1;
        removeLink(tape_);
    }
};

class Keyhole final : public Actor {
public:
    using Actor::Actor;

    void init() override
    {
        Game& g = game();
        setClip("tyle376");
        g.pushProcess(*this);
        rememberSpawnTile();
        g.level()->setGraph(spawnY, spawnX, 0);
        depth = g.getNextLowestDepth(0);
        timer = 0;
        modeAi = 0;
        dir = 2;
        frame = 1;
    }

protected:
    void act() override
    {
        Game& g = game();
        if (modeAi == 0) {
            if (!nearCamera(10, 8)) {
                g.level()->setGraph(spawnY, spawnX, 376);
                g.removeProcess(*this);
                depth = g.nextHighestDepth();
                g.removeClip(*this);
            }
            return;
        }
        if (timer == 0) {
            if (Entity* m = g.cam.obj) g.removeProcess(*m);
        }
        if (timer == 30) {
            g.state.midLevel = 0;
            g.effect("Fade_in1", 0, 0);
        }
        if (++timer == 50) {
            g.effect("Fade_out1", 0, 0);
            g.endLevel(LevelEnd::Goal, true);
        }
    }

    void collide() override {}

    void touch(Entity& obj) override
    {
        if (modeAi != 0) return;
        if (obj.type == 9) {
            // The key: its box against the keyhole, moved by its carrier.
            Entity* c = obj.carrier.get();
            const double cmx = c ? c->moveX : kUndef;
            const double cmy = c ? c->moveY : kUndef;
            const double dx = x + 10 - (obj.x + cmx + obj.w / 2);
            if (!(dx * dx < (obj.w / 2) * (obj.w / 2))) return;
            const double dy = y + 8 - (obj.y + cmy + obj.h / 2);
            if (!(dy * dy < (obj.h / 2) * (obj.h / 2))) return;
            if (!c || !(c->currentMode > 0)) return;
            open(*c);
        } else if (obj.type == 1) {
            const double dx = x + 10 - (obj.x + obj.moveX + obj.w / 2);
            const double rx = 2 + obj.w / 2;
            if (!(dx * dx < rx * rx)) return;
            const double dy = y + 8 - (obj.y + obj.moveY + obj.h / 2);
            if (!(dy * dy < (obj.h / 2) * (obj.h / 2))) return;
            // Mario on Yoshi with the key in Yoshi's mouth.
            if (game().state.marioSuit > 5 && obj.currentMode > 0) {
                auto* yo = dynamic_cast<Yoshi*>(obj.yoshi.get());
                const YoshiTongue* t = yo ? yo->tongue() : nullptr;
                if (yo && yo->holdFrame == 24 && t && t->holdingId == 310) open(obj);
            }
        }
    }

private:
    void open(Entity& mario)
    {
        game().startMusic(18, false);
        modeAi = 1;
        timer = 0;
        mario.invincible = 0;
        mario.action = 0;
        mario.spd = 0;
    }
};

} // namespace

std::unique_ptr<Actor> makeGoal(Game& game, int graph)
{
    switch (graph) {
    case 370: return std::make_unique<GoalGate>(game);
    case 375: return std::make_unique<MidwayGate>(game);
    case 376: return std::make_unique<Keyhole>(game);
    default: return nullptr;
    }
}

} // namespace smf2
