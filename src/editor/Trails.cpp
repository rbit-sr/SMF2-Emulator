#include "editor/Trails.h"

#include "smf2/Entity.h"
#include "smf2/Game.h"
#include "smf2/Layer.h"
#include "smf2/LevelData.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <unordered_map>

namespace smf2::editor {

namespace {

constexpr float kMaxStep = 60;     // a box moving further in one frame starts a new trail
constexpr float kDefaultSize = 16; // the box of a clip without a size
constexpr float kStill = 3;        // enemies and platforms moving less have no trail

} // namespace

TrailRun simulateTrails(std::string code, smf2::Input hold, int suit, int maxFrames, int entrance)
{
    TrailRun run;
    run.hold = hold;
    run.entrance = entrance;
    run.suit = suit;
    run.maxFrames = maxFrames;
    std::string err;
    const auto data = smf2::parseLevelCode(code, &err);
    run.code = std::move(code);
    if (!data) {
        run.end = std::format("the level does not load: {}", err);
        return run;
    }
    smf2::Game game;
    game.setRecordEvents(false);
    game.state.marioSuit = suit;
    game.loadLevel(*data, entrance < static_cast<int>(data->entryParam.size()) ? entrance : 0);

    // Entities seen last frame -> their trail. Pointers are only matched from
    // one frame to the next, so a reused address cannot join two trails.
    std::unordered_map<const smf2::Entity*, size_t> open, next;
    auto add = [&](const smf2::Entity* e, Trail::Kind kind, int f) {
        if (!e || next.contains(e) || !std::isfinite(e->x) || !std::isfinite(e->y)) return;
        // Level pixels: positions are on the clip's parent layer, which can sit
        // (and move) anywhere over layer 1.
        const smf2::Layer* l1 = game.level();
        const smf2::Layer* parent = e->parent ? e->parent : l1;
        const Trail::Box b{static_cast<float>(e->x + (parent && l1 ? parent->clipX - l1->clipX : 0)),
                           static_cast<float>(e->y + (parent && l1 ? parent->clipY - l1->clipY : 0)),
                           std::isfinite(e->w) && e->w > 0 ? static_cast<float>(e->w) : kDefaultSize,
                           std::isfinite(e->h) && e->h > 0 ? static_cast<float>(e->h) : kDefaultSize};
        auto grow = [&](Trail& t) {
            t.boxes.push_back(b);
            t.x0 = std::min(t.x0, b.x);
            t.y0 = std::min(t.y0, b.y);
            t.x1 = std::max(t.x1, b.x + b.w);
            t.y1 = std::max(t.y1, b.y + b.h);
        };
        if (const auto it = open.find(e); it != open.end()) {
            Trail& t = run.trails[it->second];
            const Trail::Box& last = t.boxes.back();
            if (std::abs(b.x - last.x) + std::abs(b.y - last.y) < kMaxStep) { // else a jump (a pipe, a respawn): a new trail
                grow(t);
                next.emplace(e, it->second);
                return;
            }
        }
        Trail t;
        t.kind = kind;
        t.start = f;
        t.x0 = t.x1 = b.x;
        t.y0 = t.y1 = b.y;
        grow(t);
        run.trails.push_back(std::move(t));
        next.emplace(e, run.trails.size() - 1);
    };

    int form = 0, f = 0;
    for (; f < maxFrames; ++f) {
        game.step(hold);
        if (!game.running()) {
            const smf2::LevelResult r = game.result();
            if (r.reason == smf2::LevelEnd::Exit && r.targetLevel < 0) { // to an entrance of this level
                game.loadLevel(*data, r.targetEntry);
                open.clear();
                continue;
            }
            run.end = r.reason == smf2::LevelEnd::Death || r.reason == smf2::LevelEnd::GameOver ? "died"
                      : r.reason == smf2::LevelEnd::Goal                                       ? "reached the goal"
                      : r.reason == smf2::LevelEnd::Exit ? std::format("left for level {}", r.targetLevel)
                                                         : "the level ended";
            break;
        }
        next.clear();
        const smf2::Entity* p = game.player();
        if (p) {
            add(p, Trail::Mario, f);
            const auto it = next.find(p);
            const Trail::Box mb = it != next.end() ? run.trails[it->second].boxes.back() : Trail::Box{0, 0, 0, 0};
            const float mx = mb.x + mb.w / 2, my = mb.y + mb.h / 2;
            if (p->clipName() == "Mario_0") { // the dying animation: what follows is no path
                run.marks.push_back({f, mx, my, true});
                run.end = "died";
                ++f;
                break;
            }
            const int now = p->currentMode;
            if (now >= 1 && now <= 4) {
                if (form >= 1 && now < form) run.marks.push_back({f, mx, my, false});
                form = now;
            }
        }
        // Whatever can hurt Mario (smf2::canHurtMario), then the moving platforms.
        for (smf2::ProcessNode* n : game.processes()) {
            const smf2::Entity* e = n->entity();
            if (e && e != p && smf2::canHurtMario(*e)) add(e, Trail::Enemy, f);
        }
        for (smf2::ProcessNode* n : game.platforms())
            if (const smf2::Entity* e = n->entity(); e && e != p) add(e, Trail::Platform, f);
        open.swap(next);
    }
    run.frames = f;
    if (run.end.empty()) run.end = "still going";
    // Enemies and platforms that never moved (a few pixels at most) have no path.
    std::erase_if(run.trails, [](const Trail& t) {
        if (t.kind == Trail::Mario) return false;
        const auto [left, right] = std::ranges::minmax(t.boxes, {}, &Trail::Box::x);
        const auto [top, bottom] = std::ranges::minmax(t.boxes, {}, &Trail::Box::y);
        return right.x - left.x < kStill && bottom.y - top.y < kStill;
    });
    return run;
}

} // namespace smf2::editor
