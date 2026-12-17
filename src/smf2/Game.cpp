// Port of the engine parts of SMF2/scripts/frame_1/DoAction.as:
// Build(), Start_Gamplay()'s main loop and the scoring helpers.
#include "Game.h"

#include "Blocks.h"
#include "Effects.h"
#include "Objects.h"
#include "Entity.h"
#include "Mario.h"
#include "Objects.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <format>
#include <span>

namespace smf2 {

namespace {

// Tile graphics that have their own ActionScript (enemies, items, animated
// tiles), from the DefineSprite_*_Tyle<n> folders. When one of these scrolls
// into view, the original attaches it and its script starts running.
constexpr std::array kScriptedGraphics{
    56,  57,  58,  59,  60,  61,  241, 244, 246, 277, 278, 279, 300, 301, 302, 303, 304, 305, 306, 307, 308,
    309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 319, 320, 321, 322, 323, 324, 325, 326, 327, 328, 329,
    330, 331, 332, 333, 334, 335, 336, 337, 338, 339, 340, 341, 342, 343, 344, 345, 346, 347, 348, 349, 350,
    351, 352, 353, 354, 355, 356, 357, 358, 359, 360, 361, 362, 363, 364, 365, 366, 367, 368, 369, 370, 371,
    372, 374, 375, 376, 377, 378, 379, 380, 381, 382, 383, 384, 385, 386, 387, 388, 389, 390, 391, 392, 393,
};

bool isScriptedGraphic(int graph)
{
    return std::ranges::binary_search(kScriptedGraphics, graph);
}

int intAt(std::span<const double> v, size_t i, int fallback = 0)
{
    return i < v.size() ? static_cast<int>(v[i]) : fallback;
}

double numAt(std::span<const double> v, size_t i, double fallback = 0)
{
    return i < v.size() ? v[i] : fallback;
}

} // namespace

std::string_view toString(EventKind kind)
{
    switch (kind) {
    case EventKind::Sound: return "Sound";
    case EventKind::SoundStop: return "SoundStop";
    case EventKind::Music: return "Music";
    case EventKind::Effect: return "Effect";
    case EventKind::SpawnSprite: return "SpawnSprite";
    case EventKind::ScriptedTileInView: return "ScriptedTileInView";
    case EventKind::MessageBox: return "MessageBox";
    case EventKind::UnsupportedForm: return "UnsupportedForm";
    case EventKind::LevelEnded: return "LevelEnded";
    }
    return "?";
}

std::string_view toString(LevelEnd end)
{
    switch (end) {
    case LevelEnd::None: return "None";
    case LevelEnd::Exit: return "Exit";
    case LevelEnd::Death: return "Death";
    case LevelEnd::GameOver: return "GameOver";
    case LevelEnd::GameComplete: return "GameComplete";
    case LevelEnd::Goal: return "Goal";
    }
    return "?";
}

Game::Game() = default;

Game::~Game() = default;

void Game::loadLevel(const LevelData& data, int entryId)
{
    events_.clear();
    clearLevel();
    result_ = {};
    build(data, entryId);
    drainDeferred(); // the level's first-frame scripts: tile streaming, the player
    releaseRemovedClips();
}

void Game::clearLevel()
{
    cam.obj = nullptr;
    deferred_.clear();
    process_.clear();
    platforms_.clear();
    timelines_.clear();
    garbage_.clear();
    placeholders_.clear();
    tileSlots_.clear();
    clips_.clear(); // after everything that points at them
    clipsRemoved_ = false;
    maxDepth_ = 0;
}

// ---------------------------------------------------------------------------
// Main loop
// ---------------------------------------------------------------------------

void Game::step(const Input& input)
{
    input_ = input;
    events_.clear();

    if (running_) runFrame();

    // Timeline scripts of clips outside the process list.
    if (layersAlive_) {
        for (size_t i = 0; i < timelines_.size(); ++i) {
            if (Entity* e = timelines_[i].get()) e->timeline();
        }
        std::erase_if(timelines_, [](const Ref<>& r) { return !r; });
    }

    // Frame-1 scripts of everything attached this frame.
    drainDeferred();
    releaseRemovedClips();
    ++frame_;
    noteFrames();
}

// Entity::frameSince: when each clip entered the frame it shows now.
void Game::noteFrames()
{
    for (const auto& up : clips_) {
        Entity& e = *up;
        if (!e.alive()) continue;
        const std::string_view name = e.clipName();
        if (e.shownFrame == e.frame && e.shownClip == name) continue;
        e.shownFrame = e.frame;
        e.shownClip.assign(name);
        e.frameSince = frame_;
    }
}

// Start_Gamplay()'s onEnterFrame. The loops re-read the list length and the
// slots on every iteration, like the original: objects pushed during a phase
// take part in the rest of it, and removed ones (placeholders, or clips that
// are gone) are skipped.
void Game::runFrame()
{
    auto at = [this](size_t i) -> Entity* {
        if (i >= process_.size()) return nullptr;
        Entity* e = process_[i]->entity();
        return e && e->alive() ? e : nullptr;
    };

    for (size_t i = 0; i < process_.size(); ++i) {
        if (Entity* e = at(i)) e->ai();
    }
    for (size_t i = 0; i < process_.size(); ++i) {
        if (Entity* e = at(i)) e->levelCol();
    }
    for (size_t i = 0; i < process_.size(); ++i) {
        for (size_t j = i + 1; j < process_.size(); ++j) {
            Entity* a = at(i);
            Entity* b = at(j);
            if (a && b) a->spritesCol(*b);
            a = at(i);
            b = at(j);
            if (a && b) b->spritesCol(*a);
        }
    }
    for (size_t i = 0; i < process_.size(); ++i) {
        if (Entity* e = at(i)) e->update();
    }

    if (layersAlive_) {
        cam.move();
        auto attach = [this](Layer& l, int py, int px, int graph) { onTileAttached(l, py, px, graph); };
        if (level2_) level2_->draw(cam.camX, cam.camY, attach);
        level_->draw(cam.camX, cam.camY, attach);
    }

    collectGarbage();
}

// The end of the original's onEnterFrame, literally: each placeholder is
// spliced out at its recorded index and the indices after it are rewritten.
void Game::collectGarbage()
{
    while (!garbage_.empty()) {
        ProcessNode* g = garbage_.front();
        if (g->pid >= 0 && g->pid < static_cast<int>(platforms_.size())) {
            const int from = g->pid;
            platforms_.erase(platforms_.begin() + from);
            for (size_t i = static_cast<size_t>(from); i < platforms_.size(); ++i) platforms_[i]->pid = static_cast<int>(i);
        }
        if (g->id >= 0 && g->id < static_cast<int>(process_.size())) {
            const int from = g->id;
            process_.erase(process_.begin() + from);
            for (size_t i = static_cast<size_t>(from); i < process_.size(); ++i) process_[i]->id = static_cast<int>(i);
        }
        garbage_.pop_front();
    }
    if (placeholders_.empty()) return;
    // Placeholders still referenced (only possible through the original's
    // index quirks) stay; the rest are freed.
    auto referenced = [this](const ProcessNode* p) {
        return std::ranges::find(process_, p) != process_.end() || std::ranges::find(platforms_, p) != platforms_.end();
    };
    std::erase_if(placeholders_, [&](const std::unique_ptr<Placeholder>& p) { return !referenced(p.get()); });
}

void Game::drainDeferred()
{
    // Scripts can attach more clips; those run in the same pass, after.
    for (int guard = 0; !deferred_.empty() && guard < 100000; ++guard) {
        Deferred d = std::move(deferred_.front());
        deferred_.pop_front();
        if (d.task) {
            d.task();
        } else if (d.clip->alive()) {
            d.clip->init();
        }
    }
}

// Frees clips removed this frame. Nothing can still use them: references are
// Refs (already null), and any process slot still naming one is turned into
// the empty object it behaves as.
void Game::releaseRemovedClips()
{
    if (!clipsRemoved_) return;
    clipsRemoved_ = false;
    auto replace = [this](std::vector<ProcessNode*>& list) {
        for (ProcessNode*& n : list) {
            Entity* e = n->entity();
            if (e && !e->alive()) {
                auto p = std::make_unique<Placeholder>();
                p->id = n->id;
                p->pid = n->pid;
                n = p.get();
                placeholders_.push_back(std::move(p));
            }
        }
    };
    replace(process_);
    replace(platforms_);
    std::erase_if(clips_, [](const std::unique_ptr<Entity>& e) { return !e->alive(); });
}

void Game::defer(std::function<void()> task)
{
    deferred_.push_back({nullptr, std::move(task)});
}

void Game::forgetCamera(const Entity* e)
{
    if (cam.obj == e) cam.obj = nullptr;
}

// ---------------------------------------------------------------------------
// Clips and the process list
// ---------------------------------------------------------------------------

void Game::adopt(std::unique_ptr<Entity> e, Layer* parent)
{
    e->parent = parent;
    e->depth = ++maxDepth_;
    deferred_.push_back({e.get(), nullptr});
    clips_.push_back(std::move(e));
}

void Game::pushProcess(Entity& e)
{
    process_.push_back(&e);
    e.id = static_cast<int>(process_.size()) - 1;
}

void Game::unshiftProcess(Entity& e)
{
    process_.insert(process_.begin(), &e);
    for (size_t i = 0; i < process_.size(); ++i) process_[i]->id = static_cast<int>(i);
}

void Game::pushPlatform(Entity& e)
{
    platforms_.push_back(&e);
    e.pid = static_cast<int>(platforms_.size()) - 1;
}

void Game::removeProcess(Entity& e)
{
    // Process[obj.ID] = new Object(); with ID undefined the original writes a
    // property instead of a slot and later splices index 0 (NaN -> 0); that
    // corruption is not reproduced.
    if (e.id < 0) return;
    auto p = std::make_unique<Placeholder>();
    p->id = e.id;
    if (e.id < static_cast<int>(process_.size())) process_[static_cast<size_t>(e.id)] = p.get();
    if (e.pid >= 0) {
        if (e.pid < static_cast<int>(platforms_.size())) platforms_[static_cast<size_t>(e.pid)] = p.get();
        p->pid = e.pid;
    }
    garbage_.push_back(p.get());
    placeholders_.push_back(std::move(p));
}

void Game::clearProcesses()
{
    process_.clear(); // the clips stay where they are, frozen
}

void Game::removeClip(Entity& e)
{
    if (!e.alive()) return;
    if (e.tileSlot >= 0) {
        if (auto it = tileSlots_.find(e.tileSlot); it != tileSlots_.end() && it->second == &e) tileSlots_.erase(it);
        e.tileSlot = -1;
    }
    forgetCamera(&e);
    e.life()->clip = nullptr;
    clipsRemoved_ = true;
}

int Game::getDepth(int n)
{
    // level.getNextHighestDepth() + n, and the player is moved above it.
    const int d = maxDepth_ + 1 + n;
    maxDepth_ = std::max(maxDepth_, d);
    if (cam.obj && cam.obj->currentMode != 0) {
        cam.obj->depth = d + 5;
        maxDepth_ = std::max(maxDepth_, d + 5);
    }
    return d;
}

void Game::swapToTop(Entity& e, int n)
{
    if (e.tileSlot >= 0) {
        if (auto it = tileSlots_.find(e.tileSlot); it != tileSlots_.end() && it->second == &e) tileSlots_.erase(it);
        e.tileSlot = -1;
    }
    e.depth = getDepth(n);
}

long long Game::tileSlotKey(const Layer& layer, int py, int px) const
{
    return (static_cast<long long>(layer.index) << 40) ^ (static_cast<long long>(py) << 20) ^ static_cast<long long>(px & 0xFFFFF);
}

// ---------------------------------------------------------------------------
// Levels
// ---------------------------------------------------------------------------

void Game::endLevel(LevelEnd reason, bool secretExit)
{
    result_.secretExit = secretExit;
    // Removing the level clip takes every object on it down at once.
    for (auto& e : clips_) removeClip(*e);
    layersAlive_ = false;
    running_ = false;
    result_.reason = reason;
    emit({EventKind::LevelEnded, std::string{toString(reason)}, static_cast<int>(reason)});
}

void Game::setExitTarget(int levelId, int entryId)
{
    result_.targetLevel = levelId;
    result_.targetEntry = entryId;
}

void Game::build(const LevelData& d, int entryId)
{
    state.combo = 0;
    state.textBox = d.textBox;
    if (d.switches) state.switches = *d.switches; // _root.Switch = [...]
    levelId_ = d.levelId;

    const auto& p1 = d.layer1Param;
    background_ = intAt(p1, 0, 11);
    if (background_ != 11) emit({EventKind::Effect, std::format("BG{}", intAt(p1, 0))});

    level_ = std::make_unique<Layer>(1, numAt(p1, 3), numAt(p1, 2), numAt(p1, 4), numAt(p1, 5));
    level_->defaultMode = intAt(p1, 6);
    level_->depth = intAt(p1, 8);
    for (const auto& e : d.exitParam) {
        level_->exits.push_back({intAt(e, 0), intAt(e, 1), intAt(e, 2), intAt(e, 3), intAt(e, 4)});
    }
    level_->load(d.layer1, state.switches);

    level2_.reset();
    if (d.hasLayer2()) {
        const auto& p2 = d.layer2Param;
        level2_ = std::make_unique<Layer>(2, numAt(p2, 3), numAt(p2, 2), numAt(p2, 4), numAt(p2, 5));
        level2_->depth = intAt(p2, 8);
        level2_->load(d.layer2, state.switches);
        level_->other = level2_.get();
        level2_->other = level_.get();
    }
    level_->defaultLayer = (intAt(p1, 7) != 1 && level2_) ? level2_.get() : level_.get();

    // Load_player(): the player always starts as Mario_10, which immediately
    // becomes the level's default form unless it starts by leaving a pipe/door.
    if (entryId < 0 || entryId >= static_cast<int>(d.entryParam.size())) entryId = 0;
    static constexpr std::array kNoEntry{0.0, 0.0, 0.0, 1.0};
    const std::span<const double> entry =
        d.entryParam.empty() ? std::span<const double>{kNoEntry} : d.entryParam[static_cast<size_t>(entryId)];
    auto mario = std::make_unique<MarioTransition>(*this);
    mario->x = numAt(entry, 1);
    mario->y = numAt(entry, 2);
    mario->action = intAt(entry, 0);
    mario->lr = intAt(entry, 3);
    mario->type = 1;
    mario->h = 40;
    mario->w = 14;
    mario->layer = level_->defaultLayer;
    cam.obj = mario.get();
    fireballs = 0;
    lowestDepth_ = 1 - (1 << 24);

    const auto& c = d.camParam;
    cam.camX = numAt(c, 1);
    cam.camY = numAt(c, 2);
    cam.camW = numAt(c, 3);
    cam.camH = numAt(c, 4);
    cam.autoSpd = 0;
    cam.autoVit = 0;
    cam.type = intAt(c, 0);
    cam.type1(); // Build() always runs Type_1 once, whatever the camera type

    startMusic(intAt(p1, 1), true);
    running_ = true;
    layersAlive_ = true;

    // Deferred frame-1 scripts, in attach order: the layers stream in their
    // first screen of tiles, then the player initialises. The raw layer pointers
    // are safe: loadLevel() drains these right away, and it is the only thing
    // that replaces the layers.
    auto attach = [this](Layer& l, int py, int px, int graph) { onTileAttached(l, py, px, graph); };
    defer([this, layer = level_.get(), attach] { layer->loadLevel(cam.camX, cam.camY, attach); });
    if (level2_) {
        defer([this, layer = level2_.get(), attach] { layer->loadLevel(cam.camX, cam.camY, attach); });
    }
    spawn(std::move(mario));
}

// attachMovie("Tyle" + graph) at the tile's depth: whatever clip still holds
// that depth is replaced, and tiles with a script start running.
void Game::onTileAttached(Layer& layer, int py, int px, int graph)
{
    if (graph <= 0) return; // "Tyle0" / undefined: no such clip, nothing replaced
    const long long key = tileSlotKey(layer, py, px);
    if (auto it = tileSlots_.find(key); it != tileSlots_.end()) {
        Entity* old = it->second;
        tileSlots_.erase(it);
        old->tileSlot = -1;
        removeClip(*old);
    }
    std::unique_ptr<Entity> obj = makeTileObject(*this, graph);
    if (!obj) {
        if (recordEvents_ && isScriptedGraphic(graph) && graph >= kFirstObjectGraphic) {
            emit({EventKind::ScriptedTileInView, std::format("Tyle{}", graph), graph,
                  px * static_cast<double>(kTileSize), py * static_cast<double>(kTileSize), layer.index});
        }
        return;
    }
    obj->x = px * static_cast<double>(kTileSize);
    obj->y = py * static_cast<double>(kTileSize);
    obj->tileSlot = key;
    Entity* raw = spawn(std::move(obj), &layer);
    raw->depth = py * layer.tileW + px + 1 - (1 << 24); // tile depths sit below everything attached later
    tileSlots_[key] = raw;
}

// ---------------------------------------------------------------------------
// _root helpers
// ---------------------------------------------------------------------------

void Game::emit(Event e)
{
    if (recordEvents_) events_.push_back(std::move(e));
}

void Game::sound(std::string_view name, int loops)
{
    if (recordEvents_) emit({EventKind::Sound, std::string{name}, loops});
}

void Game::stopSound(std::string_view name)
{
    if (recordEvents_) emit({EventKind::SoundStop, std::string{name}});
}

int Game::random(int n)
{
    if (n <= 0) return 0;
    return static_cast<int>(rng_() % static_cast<unsigned>(n));
}

void Game::startMusic(int id, bool loop)
{
    if (state.musicId != id) {
        state.musicId = id;
        emit({EventKind::Music, loop ? "loop" : "once", id});
    }
}

void Game::stopGameplay()
{
    if (level_) {
        level_->spd = 0;
        level_->vit = 0;
    }
    if (level2_) {
        level2_->spd = 0;
        level2_->vit = 0;
    }
    cam.autoSpd = 0;
    cam.autoVit = 0;
}

void Game::addCoin()
{
    if (++state.coin == 100) {
        addLive();
        state.coin = 0;
    }
}

void Game::addLive()
{
    sound("lifeplus");
    ++state.live;
}

void Game::addReserve(int itemType)
{
    if (itemType == 0) {
        if (state.reserve > 0) {
            // The item drops from the top of the screen as a Reserve_power_up sprite.
            const double x = level_ ? -level_->clipX + 150 : 150;
            const double y = level_ ? -level_->clipY + 12 : 12;
            spawnReserveItem(*this, state.reserve, x, y)->depth = getDepth(0);
            state.reserve = 0;
            sound("reserve_release");
        }
    } else if (state.reserve < itemType) {
        state.reserve = itemType;
    }
}

void Game::addPoint(int points, bool combo, bool playSound, bool display, double px, double py)
{
    static constexpr std::array<int, 6> kComboPoints = {0, 100, 200, 400, 800, 1000};
    int comboStep = 0;
    if (combo) {
        comboStep = ++state.combo;
        if (comboStep < 6) {
            points = kComboPoints[static_cast<size_t>(comboStep)];
            if (playSound) sound(std::format("hit{}", state.combo));
        } else {
            addLive();
            points = 0;
        }
    }
    if (display) {
        // Combo = the step this display belongs to (0 when not part of a combo).
        if (EffectClip* c = effect("Combo_point", px, py, points)) c->combo = comboStep;
    }
    state.points += points;
}

bool Game::checkIfInScreen(const Layer& layer, int px, int py) const
{
    const int tx = asInt((px * kTileSize + layer.posX) / kTileSize);
    const int ty = asInt((py * kTileSize + layer.posY) / kTileSize);
    const int cx = asInt((-cam.camX + kStageCentreX) / kTileSize);
    const int cy = asInt((-cam.camY + kStageCentreY) / kTileSize);
    const int dx = tx - cx;
    if (dx * dx > 64) return false;
    const int dy = ty - cy;
    return dy * dy <= 36;
}

int Game::searchExit(int px, int py, int exitType) const
{
    if (!level_) return -1;
    for (size_t i = 0; i < level_->exits.size(); ++i) {
        const ExitEntry& e = level_->exits[i];
        if (e.px == px && e.py == py && e.type == exitType) return static_cast<int>(i);
    }
    return -1;
}

const ExitEntry& Game::exitAt(int index) const
{
    return level_->exits.at(static_cast<size_t>(index));
}

void Game::spawnHitBox(Layer& layer, int px, int py, int hitType)
{
    // attachMovie("Hit_box", ..., py * tile_w + px + 1): the block's tile depth,
    // so the Hit_box replaces the block's clip until it attaches the result.
    HitBox* hb = spawn(std::make_unique<HitBox>(*this, layer, px * static_cast<double>(kTileSize),
                                                py * static_cast<double>(kTileSize), hitType),
                       &layer);
    takeTileSlot(layer, py, px, *hb);
}

void Game::takeTileSlot(Layer& layer, int py, int px, Entity& e)
{
    const long long key = tileSlotKey(layer, py, px);
    if (auto it = tileSlots_.find(key); it != tileSlots_.end() && it->second != &e) {
        Entity* old = it->second;
        tileSlots_.erase(it);
        old->tileSlot = -1;
        removeClip(*old);
    }
    e.tileSlot = key;
    e.depth = py * layer.tileW + px + 1 - (1 << 24); // as onTileAttached()
    tileSlots_[key] = &e;
}

const Entity* Game::tileClip(const Layer& layer, int py, int px) const
{
    const auto it = tileSlots_.find(tileSlotKey(layer, py, px));
    return it != tileSlots_.end() && it->second->alive() ? it->second : nullptr;
}

void Game::spawnBoxObject(Layer& layer, int px, int py, int boxType)
{
    spawn(std::make_unique<BoxObject>(*this, layer, px * static_cast<double>(kTileSize),
                                      py * static_cast<double>(kTileSize), boxType), &layer);
}

EffectClip* Game::effect(std::string_view clip, double px, double py, int value, Layer* parent)
{
    if (recordEvents_) emit({EventKind::Effect, std::string{clip}, value, px, py, parent ? parent->index : 1});
    if (std::unique_ptr<Actor> a = makeEffect(*this, clip)) {
        a->x = px;
        a->y = py;
        auto* e = dynamic_cast<EffectClip*>(a.get());
        if (e && e->kind() == EffectClip::Kind::ComboPoint) {
            e->points = value;
            e->combo = state.combo;
        }
        spawn(std::move(a), parent);
        return e;
    }
    return nullptr;
}

} // namespace smf2
