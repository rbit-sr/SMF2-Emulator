// The engine: _root's globals, the main loop and the helper functions the
// object scripts call (Add_Coin, search_exit, ...).
//
// Menus, the world map and level loading are not part of this port. The host
// feeds a level with loadLevel(), calls step() once per frame, and decides what
// to do when result() says the level has ended.
#pragma once

#include "Camera.h"
#include "Core.h"
#include "Entity.h"
#include "Layer.h"
#include "LevelData.h"

#include <array>
#include <deque>
#include <functional>
#include <memory>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace smf2 {

class EffectClip;

// _root globals that persist across levels, with the values the original starts with.
struct GameState {
    int coin = 0;
    int live = 5;
    int reserve = 1; // item in the reserve box (1 = mushroom)
    int points = 0;
    int combo = 0;
    std::array<int, 4> switches{254, 255, 256, 257}; // switch-palace block graphics
    // _root.Mario_Suit: 1 small, 2 big, 3 fire, 4 cape; +5 riding Yoshi.
    // Starts as small Mario (the original starts at 6, small Mario on Yoshi).
    int marioSuit = 1;
    int musicId = 0;
    std::string textBox; // the current level's message-block text
    // _root.Mid_Level: the level whose midway gate was passed (0 = none).
    // Dying there restarts at entry 1 (see LevelResult).
    int midLevel = 0;
};

enum class LevelEnd {
    None,     // still running, or nothing loaded yet
    Exit,     // Mario went through a door or pipe exit
    Death,    // Mario died; a life was taken
    GameOver, // Mario died with no lives left
    Goal,     // goal gate or keyhole (secretExit) passed
    GameComplete, // the ending (tyle381 after the last boss): _root.gotoAndStop(2)
};

std::string_view toString(LevelEnd end);

struct LevelResult {
    LevelEnd reason = LevelEnd::None;
    // For Death: the level to retry and its entry (1 past the midway gate).
    // For Exit: where the exit leads (Exit_Param[3], Exit_Param[4]). To follow
    // it, loadLevel() that level with that entry. It may be the same level
    // (doors to bonus rooms on the other layer of the map, ...).
    int targetLevel = -1;
    int targetEntry = 0;
    // For Goal: the keyhole (Level_node[8]) rather than the gate (Level_node[7]).
    bool secretExit = false;
};

class Game {
public:
    Game();
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    // Builds the level and places Mario at the given Entry_Param index (0 if out
    // of range). Discards whatever was running. Afterwards events() holds the
    // level-start events (music, scripted tiles in the first screen).
    void loadLevel(const LevelData& level, int entryId = 0);

    // Advances one frame (the game runs at a fixed frame rate; there is no dt).
    // Does nothing once the level has ended.
    void step(const Input& input);

    // --- State for the host / a renderer -------------------------------------
    GameState state;
    Camera cam;
    int fireballs = 0; // _root.Fireball: Mario's fireballs on screen (reset per level)
    Ref<> inv;         // _root.level.inv: the current Mario_invincible clip
    // _root.level.Pow: the P-switch clip named "Pow" while its effect runs.
    // Its mode (Mode) holds the music to restore.
    Ref<> pow;
    // _root.level.Auto_scroll: the tyle380 scroller, if one is running.
    Ref<> autoScroll;

    bool running() const { return running_; }
    const LevelResult& result() const { return result_; }
    long long frameCount() const { return frame_; }
    const Input& input() const { return input_; }
    Layer* level() const { return level_.get(); }
    Layer* level2() const { return level2_.get(); }
    // Layer_1_Param[0]: the "BG<n>" clip behind the level (11 = none).
    int background() const { return background_; }
    Entity* player() const { return cam.obj; } // null once the player's clip is gone
    // _root.Process: clips and the empty placeholders remove_process() leaves
    // until the end of the frame. Use ProcessNode::entity() to get the clip.
    std::span<ProcessNode* const> processes() const { return process_; }
    std::span<ProcessNode* const> platforms() const { return platforms_; } // _root.Plaforms
    // Every clip on the level, in attach order (for a renderer: sort by depth).
    std::span<const std::unique_ptr<Entity>> clips() const { return clips_; }
    // Emitted during the last step() (or loadLevel()).
    std::span<const Event> events() const { return events_; }
    // Headless hosts that never read events() can turn recording off: emit(),
    // sound() and the rest then do nothing (the simulation is unaffected).
    void setRecordEvents(bool on) { recordEvents_ = on; }
    bool recordEvents() const { return recordEvents_; }

    // --- Services used by objects and tiles (the _root.* functions) -----------
    void emit(Event e);
    void sound(std::string_view name, int loops = 0); // Sound.start(0, loops)
    void stopSound(std::string_view name);
    // random(n): 0..n-1. Deterministic: the sequence restarts with seed().
    int random(int n);
    void seed(unsigned s) { rng_.seed(s); }
    void startMusic(int id, bool loop);
    // A visual clip (Explode, Hit_star, Combo_point, ...): an Effect event,
    // and for the clips with a script (see Effects.h) the clip itself.
    EffectClip* effect(std::string_view clip, double x, double y, int value = 0, Layer* parent = nullptr);

    // attachMovie(): the clip exists right away (the caller may set fields);
    // its init() (frame-1 script) runs at the end of the frame, in attach order.
    // parent null = _root.level. Returns a non-owning pointer, valid until the
    // end of the frame in which the clip is removed.
    template <class T>
    T* spawn(std::unique_ptr<T> e, Layer* parent = nullptr)
    {
        T* raw = e.get();
        adopt(std::move(e), parent);
        return raw;
    }

    // _root.Process.push(this); ID = _root.Process.length - 1. Takes effect
    // immediately: the running frame's loops see the new entry.
    void pushProcess(Entity& e);
    // _root.Process.unshift(this), then every ID renumbered.
    void unshiftProcess(Entity& e);
    // remove_process(obj): swaps the slot for an empty object, spliced out at
    // the end of the frame (exactly as the original, including its quirks).
    void removeProcess(Entity& e);
    void pushPlatform(Entity& e);  // _root.Plaforms.push(this); P_ID = ...
    void clearProcesses();         // _root.Process = new Array()
    // Clips whose own timeline runs a script every frame (see Entity::timeline).
    void addTimeline(Entity& e) { timelines_.emplace_back(&e); }
    // this.removeMovieClip(): references to the clip go null at once; memory
    // is released at the end of the frame.
    void removeClip(Entity& e);
    // swapDepths(_root.get_depth(n)): leave the tile depth (so re-streamed
    // tiles no longer replace this clip) and move to the top for drawing.
    void swapToTop(Entity& e, int n = 0);
    int getDepth(int n); // _root.get_depth(n)
    int nextHighestDepth() { return ++maxDepth_; } // swapDepths(level.getNextHighestDepth())
    int levelId() const { return levelId_; }       // _root.Level_ID
    // _root.getNextLowestDepth(n): below the tiles (Lowest_depth starts at 1
    // per level, tiles sit at 1 + index; both are shifted like tile depths).
    int getNextLowestDepth(int n) { return lowestDepth_ += -1 + n; }
    // layer.attachMovie("Tyle" + graph[py][px]) at the tile's own depth.
    void attachTile(Layer& layer, int py, int px) { onTileAttached(layer, py, px, layer.graphAt(py, px)); }
    // layer.attachMovie("Tyle" + graph) at the tile's depth, whatever graph[py][px] holds.
    void attachTileAs(Layer& layer, int py, int px, int graph) { onTileAttached(layer, py, px, graph); }

    // Stops the level (the original's Load_Screen()): every object on it is removed.
    void endLevel(LevelEnd reason, bool secretExit = false);
    void setExitTarget(int levelId, int entryId);
    void stopGameplay();

    void addCoin();
    void addLive();
    void addReserve(int type);
    void addPoint(int points, bool combo, bool playSound, bool display, double px, double py);

    bool checkIfInScreen(const Layer& layer, int px, int py) const;
    int searchExit(int px, int py, int type) const;
    const ExitEntry& exitAt(int index) const;

    void spawnHitBox(Layer& layer, int px, int py, int hitType);
    // The clip attached at a tile's depth, if one still holds it: in Flash it
    // replaced the tile's own clip, so a renderer shows it instead of the tile.
    const Entity* tileClip(const Layer& layer, int py, int px) const;
    void spawnBoxObject(Layer& layer, int px, int py, int boxType);

private:
    // One entry of the end-of-frame queue: a clip awaiting init(), or a plain
    // task (layer streaming).
    struct Deferred {
        Entity* clip = nullptr;
        std::function<void()> task;
    };
    struct Placeholder final : ProcessNode {};

    void adopt(std::unique_ptr<Entity> e, Layer* parent);
    void runFrame();
    void collectGarbage();
    void drainDeferred();
    void releaseRemovedClips();
    void noteFrames();
    void clearLevel();
    void defer(std::function<void()> task);
    void forgetCamera(const Entity* e); // null cam.obj if it points at e
    void build(const LevelData& data, int entryId);
    void onTileAttached(Layer& layer, int py, int px, int graph);
    // Puts e at a tile's depth (attachMovie there): the clip holding it goes.
    void takeTileSlot(Layer& layer, int py, int px, Entity& e);
    long long tileSlotKey(const Layer& layer, int py, int px) const;

    std::unique_ptr<Layer> level_;
    std::unique_ptr<Layer> level2_;
    int background_ = 11;
    std::vector<std::unique_ptr<Entity>> clips_;
    std::vector<ProcessNode*> process_;
    std::vector<ProcessNode*> platforms_;
    std::vector<Ref<>> timelines_;
    std::minstd_rand rng_{12345};
    std::deque<ProcessNode*> garbage_;
    std::vector<std::unique_ptr<Placeholder>> placeholders_;
    std::unordered_map<long long, Entity*> tileSlots_; // clips still at a tile's depth
    bool clipsRemoved_ = false;
    int maxDepth_ = 0;
    int levelId_ = -1;
    int lowestDepth_ = 1 - (1 << 24);
    std::deque<Deferred> deferred_;
    std::vector<Event> events_;
    bool recordEvents_ = true;
    Input input_;
    LevelResult result_;
    long long frame_ = 0;
    bool running_ = false;
    bool layersAlive_ = false;
};

} // namespace smf2
