// Base class for every clip with a script (_root.Process members and the
// objects that step in and out of it: carried shells, Yoshi, ...).
#pragma once

#include <array>
#include <limits>
#include <memory>
#include <string>
#include <string_view>

namespace smf2 {

class Game;
class Layer;
class Entity;

// AS2 "undefined" for numeric fields that some objects never set but others
// read (obj.dir on Mario, ...). NaN behaves like undefined in the comparisons
// the scripts use: <, >, == are false, != is true.
inline constexpr double kUndef = std::numeric_limits<double>::quiet_NaN();

// Mario_invincible's ColorMatrixFilters (Movement_x): a star Mario cycles
// through 0..3, one per frame, and keeps 3 when the star runs out. Flash's
// 4x5 layout, row by row: out channel = a*R + b*G + c*B + d*A + offset (0..255).
inline constexpr std::array<std::array<float, 20>, 4> kStarFilters{{
    {2, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0},
    {1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0},
    {1, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0},
    {1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 2, 0},
}};

// A slot in _root.Process or _root.Plaforms: a clip, or the empty Object that
// remove_process() leaves behind until the end-of-frame garbage collection.
struct ProcessNode {
    virtual ~ProcessNode() = default;
    virtual Entity* entity() { return nullptr; }

    int id = -1;  // ID: index in _root.Process (-1 = undefined)
    int pid = -1; // P_ID: index in _root.Plaforms (-1 = undefined)
};

// Shared liveness of a clip. Refs point here; removeMovieClip() clears it.
struct ClipLife {
    Entity* clip = nullptr;
};

// A reference to another clip, as the scripts keep them (holding, yoshi,
// Carrier, ...). It reads as null once that clip has been removed, which is
// what an AS reference to a removed clip does.
template <class T = Entity>
class Ref {
public:
    Ref() = default;
    Ref(T* e); // NOLINT(google-explicit-constructor): mirrors AS assignment
    Ref(std::nullptr_t) {}

    T* get() const { return life_ && life_->clip ? static_cast<T*>(life_->clip) : nullptr; }
    T* operator->() const { return get(); }
    explicit operator bool() const { return get() != nullptr; }
    void reset() { life_.reset(); }

    friend bool operator==(const Ref& a, const Ref& b) { return a.get() == b.get(); }
    friend bool operator==(const Ref& a, const Entity* b) { return a.get() == b; }

private:
    std::shared_ptr<ClipLife> life_;
};

// Field names follow the ActionScript ones (x = _x, moveX = move_x, layerId =
// Layer_id, ...) because tile handlers and other objects read and write them
// directly, like the original duck-typed code. Virtual callbacks default to
// no-ops, which matches calling a method the clip does not define.
//
// Ownership: Game owns every clip from spawn() until removeClip() plus the end
// of that frame. Membership in the process list is separate (pushProcess /
// removeProcess), as in the original.
class Entity : public ProcessNode {
public:
    explicit Entity(Game& game) : game_{game}, life_{std::make_shared<ClipLife>(ClipLife{this})} {}
    ~Entity() override { life_->clip = nullptr; }
    Entity(const Entity&) = delete;
    Entity& operator=(const Entity&) = delete;

    Entity* entity() override { return this; }
    Game& game() const { return game_; }
    const std::shared_ptr<ClipLife>& life() const { return life_; }
    bool alive() const { return life_->clip != nullptr; }

    // Linkage name of the clip, for a renderer ("Mario_1", "tyle308", ...).
    virtual std::string_view clipName() const { return {}; }
    // The box height the clip's pictures are laid out for, for a renderer that
    // places them by the box. Usually h; Mario crouching shrinks h and moves _y
    // down by the same amount, and his art moves with _y (the crouching frame
    // is drawn higher in the clip to make up for it), so his is the standing h.
    virtual double artH() const { return h; }

    // The clip's frame-1 script. Flash runs it after the code that attached the
    // clip has finished, so spawners can set fields first (see Game::spawn).
    virtual void init() {}

    // Per-frame phases, in the order the main loop calls them.
    virtual void ai() {}
    virtual void levelCol() {}
    virtual void spritesCol(Entity& /*other*/) {}
    virtual void update() {}

    // Callbacks invoked by tile handlers and by other objects.
    virtual void hitRoof() {}
    virtual void hitFloor() {}
    virtual bool die(int /*type*/) { return false; }
    virtual void changeMode(int /*modeId*/) {}
    virtual void getOnVines(int /*px*/, int /*py*/) {}
    virtual void getOnWall(double /*pos*/, int /*dir*/) {}
    virtual void getOutOfWater(int /*px*/, int /*py*/) {}
    virtual bool getOnYoshi(Entity& /*yoshi*/) { return false; }
    virtual bool getObject() { return false; }               // Get_object(): grab what is touched
    virtual bool eated(Entity& /*yoshi*/) { return false; }  // Eated(): swallowed by Yoshi
    virtual void powerUp(Entity& /*mario*/) {}                // power_up(obj): an item Yoshi swallowed
    virtual void platformCol(Entity& /*obj*/) {}             // col(): moving platforms
    virtual void forceOff() {}                                // Force_off()
    virtual void heldMove(int /*frame*/) {}                   // Move(frame): carried by holding's Carrier
    virtual int rideMove(Entity& /*mario*/, int frameId) { return frameId; } // Yoshi's Move(obj, frame)
    // A frame script on the clip's own timeline (clips outside the process
    // list that animate themselves, like Turn_box). Called once per frame
    // after the main loop for clips registered with Game::addTimeline().
    virtual void timeline() {}
    // holding_x[frame] / holding_y[frame] of a carrier; false = undefined.
    virtual bool holdingAt(int /*frame*/, double& /*dx*/, double& /*dy*/) const { return false; }

    double x = 0;
    double y = 0;
    double w = 0;
    double h = 0;
    double moveX = 0;
    double moveY = 0;
    double spd = 0; // horizontal speed
    double vit = 0; // vertical speed
    double dir = kUndef;
    int jump = 0;   // 0 = on the ground
    int slope = 0;
    // _type: 1 player, 2 shell, 3 thrown, 4 fireball, 5 enemy, 10/11 items.
    // Undefined (NaN) on clips that never set it (coins, effects), which fails
    // every comparison as in AS.
    double type = kUndef;
    int mode = 0;   // requested form ("Mode")
    int currentMode = 0;
    int jumpOff = 0;
    int invincible = 0;
    int lr = 0;     // facing
    int action = 0;
    int slide = 0;
    int crouch = 0;
    Layer* layer = nullptr;        // Layer: the layer the object stands on / moves with
    Layer* layerId = nullptr;      // Layer_id: the layer being collision-tested right now
    Layer* defaultLayer = nullptr; // Default_layer
    Ref<> carrier;                 // Carrier: who is holding this object
    Ref<> holding;                 // what this object holds (Mario, Yoshi's mouth)
    int holdingType = 0;
    int holdingDelay = 0;
    int holdingId = 0;
    Ref<> yoshi;                   // the Yoshi Mario rides

    // Clip state for a renderer.
    Layer* parent = nullptr; // the clip's parent; null = _root.level
    bool visible = true;
    int alpha = 100;         // _alpha (blinking while invincible)
    int colorFilter = -1;    // filters: a ColorMatrixFilter from kStarFilters (star palette), -1 none
    double rotation = 0;     // _rotation, degrees
    int frame = 1;           // gotoAndStop() target
    // When the clip entered its current frame (Game::frameCount() after that
    // step), for nested animations: in Flash a sprite placed in a frame starts
    // when the frame is entered and keeps playing whether or not it is on
    // screen. Game::step() keeps it up to date for every clip; shownFrame and
    // shownClip are what it refers to (if they differ from frame and
    // clipName(), the clip changed after the last step: the animation is new).
    long long frameSince = 0;
    int shownFrame = 0;
    std::string shownClip;
    int depth = 0;
    long long tileSlot = -1; // the tile depth this clip was attached at, until it swaps away

private:
    Game& game_;
    std::shared_ptr<ClipLife> life_;
};

template <class T>
Ref<T>::Ref(T* e) : life_{e ? e->life() : nullptr}
{
}

// What can hurt Mario, by _type: kicked shells (2, 3), enemies (5), enemy shots
// such as plant fireballs and Chucks' balls (10, which the plants themselves
// also use), hazards (11) and bosses (17). Not the player, nor cannon bodies
// (tyle377), which only fire. For smf2_edit's trails.
inline bool canHurtMario(const Entity& e)
{
    const double t = e.type; // NaN on clips that never set it: matches nothing
    if (!(t == 2 || t == 3 || t == 5 || t == 10 || t == 11 || t == 17)) return false;
    const std::string_view name = e.clipName();
    return name.substr(0, 6) != "Mario_" && name != "tyle377";
}

} // namespace smf2
