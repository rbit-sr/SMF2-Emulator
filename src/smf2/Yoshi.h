// Yoshi (Tyle300) and his tongue. Mario's riding forms (Mario_6..9) drive him
// through rideMove() (the original's Move(obj, frame_id)) and the tongue
// through extendTongue(); the keyhole reads holdFrame and the tongue.
#pragma once

#include "Actor.h"

namespace smf2 {

class YoshiTongue;

class Yoshi final : public Actor {
public:
    using Actor::Actor;

    void init() override;
    bool die(int type) override;
    // Move(obj, frame_id): follow the rider, play the animation, dismount
    // when jumpOff is set. Returns the frame the rider shows.
    int rideMove(Entity& mario, int frameId) override;

    YoshiTongue* tongue() const;
    // Tongue.extend_tongue(rider)
    void extendTongue(Entity& rider);

    bool jumpOff = false;     // Jump_off: X held by the rider (or hit)
    int holdFrame = 0;        // Hold_frame: 24 = mouth full
    double currentFrame = 7;  // Current_frame (NaN when a table lookup misses)

protected:
    void act() override;
    void collide() override;
    void touch(Entity& obj) override;
    void step() override;

private:
    void animate(); // the frame stepping shared by Move() and update()

    bool ready_ = false; // the frame-1 script has run (the egg pushes Yoshi before that)
    Ref<> tongue_;
    double lastFrame_ = 0;
    double frameRate_ = 0;
    double animFrame_ = 2; // Frame
    double next_ = 0;      // Next
};

// The tongue clip: in the process list only while it is out or holding
// something. Eated(obj) handlers fill holding / holdingDelay / holdingType /
// holdingId (Entity fields) of this object.
class YoshiTongue final : public Actor {
public:
    using Actor::Actor;

    void init() override;
    void extend(Entity& rider); // extend_tongue(obj)
    void follow();              // Move(), called by Yoshi every frame

    Ref<> yoshi;

protected:
    void act() override;
    void collide() override {}
    void touch(Entity& obj) override;

private:
    void blow(int f); // Blowed(frame): spit out what is held

    int out_ = 0;
    int animFrame_ = 0; // Frame
    int delay_ = 0;
    Ref<> rider_;
};

} // namespace smf2
