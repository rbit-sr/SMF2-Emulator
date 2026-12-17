// The player. In the original every "form" of Mario is a separate clip
// (Mario_<mode>), and changing form attaches a new clip, copies the fields
// over and removes the old one. That structure is kept here because it decides
// the player's position in the process list.
//
// Mode numbers: the suit (1 small, 2 big, 3 fire, 4 cape), plus
//   +5 riding Yoshi, +10 climbing, +15 carrying, +25 underwater levels
//   (Layer_1_Param[6]), +50 running on a wall; 0 death, 5 cape flight,
//   10 pipe/door transition.
#pragma once

#include "Actor.h"

#include <memory>

namespace smf2 {

class MarioBase : public Actor {
public:
    using Actor::Actor;

    // The field transfer done by every Change_mode().
    void copyFrom(const MarioBase& other);

    int timer = 0;
    int depthHint = 0; // Depth: the old clip's depth, taken over in init()

protected:
    // Change_mode(): attach the clip for modeId, hand over the fields and the
    // camera, and remove this one. The new form initialises at the end of the
    // frame; the returned pointer is non-owning.
    MarioBase* replaceWithForm(int modeId);

    // Level_col() of the land forms: moving platforms, staying on screen,
    // falling out of the level, then the three layer passes.
    // setAction: the auto-scroll push turns Mario (action = 1/2); off while flying.
    // clampTop (swimming): Mario cannot leave the screen at the top.
    void landLevelCol(bool setAction = true, bool clampTop = false);
    // Get_out_of_water() of the swimming forms once they are moving up: back
    // to land at the surface (a jump out with up held), or stay in the water.
    void leaveWater(int px);
};

// Creates the clip for a mode id. Every Mario_<n> clip of the game is ported;
// ids without a clip (e.g. 15, 30) never occur with a valid suit (1-4). They
// get the nearest form and an UnsupportedForm event so the game keeps running.
std::unique_ptr<MarioBase> makeMarioForm(Game& game, int modeId);

// Mario_1/2/3/4 (small, big, fire, cape) and Mario_16/17/18/19 (the same,
// carrying). The cape forms add the run-up flight (Mario_5 takes over once it
// lifts off), gliding (vit capped at 4 while up is held) and a Mario_cape_1 clip.
class MarioGround final : public MarioBase {
public:
    // water: Mario_26..29 / Mario_41..44 (Layer_1_Param[6] = 25): swimming.
    MarioGround(Game& game, int suit, bool carrying, bool water = false);

    std::string_view clipName() const override;
    double artH() const override { return crouch == 30 ? standH() : h; }
    void init() override;

    void hitRoof() override;
    void hitFloor() override;
    bool die(int type) override;
    void changeMode(int modeId) override;
    bool getOnYoshi(Entity& yoshi) override;
    bool getObject() override;
    void getOnVines(int px, int py) override;
    void getOnWall(double pos, int dir) override;
    void getOutOfWater(int px, int py) override;

    // holding_x / holding_y: where a carried object sits, per animation frame.
    bool holdOffset(int frame, double& dx, double& dy) const;
    bool holdingAt(int f, double& dx, double& dy) const override
    {
        return carrying_ && holdOffset(f, dx, dy);
    }

protected:
    void act() override;
    void collide() override;
    void checkCol(Layer* layer) override;
    void step() override;

private:
    void updateFrame();
    double crouchDelta() const { return suit_ == 1 ? 10 : 14; }
    double standH() const { return suit_ == 1 ? 20 : 34; }
    void moveCape(int frameId); // Cape.Move(frame_id)

    int suit_;
    bool carrying_;
    bool water_;
    int keyOff_ = 0; // Key_off: fire button held
    // Water forms only.
    int maxSpd_ = 4;  // Max_spd: 4 swimming, 2 on the floor (set by hit_floor)
    int keyHold_ = 0; // Key_hold: 1 = up held since the last stroke, 2 = bumped a roof
    // Cape forms only.
    int flySpeed_ = 20; // fly_speed: frames of full-speed running left before take-off
    bool fly_ = false;
    int height_ = 0;    // Height: climb left during take-off
    Ref<> cape_;        // the Mario_cape_1 clip
};

// Mario_5: cape flight. Pushing towards the flight direction pitches up
// (action_frame 0..5), pulling back dives and, released from a climb, swoops
// up by vit_para. Letting go of X or landing switches back to Mario_4.
class MarioFlight final : public MarioBase {
public:
    using MarioBase::MarioBase;

    std::string_view clipName() const override { return "Mario_5"; }
    void init() override;
    void hitRoof() override;
    void hitFloor() override;
    bool die(int type) override;
    void changeMode(int modeId) override;

protected:
    void act() override;
    void collide() override { landLevelCol(false); }
    void checkCol(Layer* L) override { probeBoxTall(L); }
    void step() override;

private:
    double pitch_ = 0; // action_frame (steps of 0.5)
    double para_ = 0;
};

// Mario_6/7/8/9: riding Yoshi (small, big, fire, cape). Yoshi follows Mario
// and picks the animation frame (Yoshi::rideMove); X held makes Yoshi drop
// him off, Space sticks out the tongue. Getting hit as big Mario only shrinks
// him; as small Mario, Yoshi runs away (a hit while blinking is ignored).
class MarioYoshi final : public MarioBase {
public:
    // water: Mario_31..34, the same under water (swimming).
    MarioYoshi(Game& game, int suit, bool water = false) : MarioBase{game}, suit_{suit}, water_{water} {}

    std::string_view clipName() const override;
    double artH() const override { return crouch == 30 ? standH() : h; }
    void init() override;
    void hitRoof() override;
    void hitFloor() override;
    void getOutOfWater(int px, int py) override;
    bool die(int type) override;
    void changeMode(int modeId) override;

protected:
    void act() override;
    void collide() override { landLevelCol(true, water_); }
    void checkCol(Layer* L) override { probeBoxTall(L); }
    void step() override;

private:
    double standH() const { return suit_ == 1 ? 34 : 38; }
    double crouchH() const { return suit_ == 1 ? 20 : 28; }
    int ride(); // gotoAndStop(yoshi.Move(this, action_frame[...]))

    int suit_;
    bool water_;
    int maxSpd_ = 4;  // Max_spd (water)
    int keyHold_ = 0; // Key_hold (water)
    // Mario_9 only. fly_speed is never counted down here, so the take-off
    // never happens; only the glide (vit capped at 4) works.
    int flySpeed_ = 20;
    bool fly_ = false;
    int height_ = 0;
    Ref<> cape_;
};

// Mario_11/12/13/14 (and Mario_36..39 under water): climbing a vine or a
// fence. Free movement in 4 directions while the vine tiles keep switching
// Mario back to this form; X jumps off (a swim stroke under water). Landing
// on a floor goes back to the walking form.
class MarioClimb final : public MarioBase {
public:
    MarioClimb(Game& game, int suit, bool water = false) : MarioBase{game}, suit_{suit}, water_{water} {}

    std::string_view clipName() const override;
    void init() override;
    void hitFloor() override;
    bool die(int type) override;
    void changeMode(int modeId) override;

protected:
    void act() override;
    void collide() override { landLevelCol(false); }
    void checkCol(Layer* L) override
    {
        if (suit_ == 1) probeBox(L);
        else probeBoxTall(L);
    }
    void step() override;

private:
    int suit_;
    bool water_;
    int actionFrame_ = 0;
    int climbFrame_ = 0; // frame: 1/2 alternate while moving
};

// Mario_51/52/53/54: running up a wall (entered from a full-speed run into a
// wall tile, see Get_on_wall). Wall tracks the phase: 0 running at the wall,
// 1/4 turned sideways and running up (right/left), 2/6 reached the top edge
// (Top) and stepping over it. Releasing the direction, pushing up or the
// opposite direction, or bumping a roof drops Mario off (Force_off).
class MarioWall final : public MarioBase {
public:
    MarioWall(Game& game, int suit) : MarioBase{game}, suit_{suit} {}

    std::string_view clipName() const override;
    void init() override;
    void hitRoof() override { forceOff(); }
    bool die(int type) override;
    void getOnWall(double pos, int dir) override;
    void changeMode(int modeId) override;

    // Wall / Top handed over by Change_mode to another wall form; unset
    // (undefined) when coming from any other form.
    bool phaseSet = false;
    int wall = 0;
    double top = 0;

protected:
    void act() override;
    void collide() override;
    void checkCol(Layer* L) override;
    void step() override;

private:
    double size() const { return suit_ == 1 ? 20 : 34; } // standing height = sideways width
    void forceOff();
    void moveCape(int frameId);

    int suit_;
    Ref<> cape_; // Mario_54: the Mario_cape_3 clip
};

// Mario_10: walking through a door or a pipe. action selects the animation:
// 1 door, 2/3 pipe up/down out, 4/5 pipe down/up in, 6/7 pipe right/left out,
// 8/9 pipe left/right in. Actions that go in end the level (LevelEnd::Exit).
class MarioTransition final : public MarioBase {
public:
    using MarioBase::MarioBase;

    std::string_view clipName() const override { return "Mario_10"; }
    void init() override;
    void changeMode(int modeId) override;

protected:
    void act() override;
    void collide() override {}
    void step() override;
};

// Mario_0: the death animation. Empties the process list (the world freezes),
// then after 100 frames costs a life and leaves the level.
class MarioDead final : public MarioBase {
public:
    using MarioBase::MarioBase;

    std::string_view clipName() const override { return "Mario_0"; }
    void init() override;

protected:
    void act() override;
    void collide() override {}
};

// Mario_invincible: counts down the invincibility after getting hurt (blinking)
// or from a star (invincible == 2: 300 frames, star music).
class MarioInvincible final : public Actor {
public:
    using Actor::Actor;
    void init() override;

protected:
    void act() override;
    void collide() override {}

private:
    int musicAfter_ = 0;
    int phase_ = -1;
};

} // namespace smf2
