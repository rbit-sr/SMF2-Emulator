// Visual clips with a script: Hit_star, Explode, Explode2, explode3, Splash
// and Combo_point. They draw nothing the simulation reads, but they are
// members of _root.Process like everything else (they shift the indices of
// later objects), and Combo_point resets _root.Combo when it disappears.
#pragma once

#include "Actor.h"

#include <memory>
#include <string_view>

namespace smf2 {

class EffectClip final : public Actor {
public:
    enum class Kind { HitStar, Explode, Explode2, Explode3, Splash, ComboPoint };

    EffectClip(Game& game, Kind kind);
    void init() override;

    Kind kind() const { return kind_; }
    int points = 0; // Combo_point: Points (drawn with the n0..n9 digit clips)
    int combo = 0;  // Combo_point: the _root.Combo value it was made for
    double spread = 0; // explode3: how far the four pieces have moved apart

protected:
    void act() override;
    void collide() override {}

private:
    Kind kind_;
    int counter_ = 0; // Frame
    int timer_ = 0;   // Timer
    double height_ = 0;
};

// Jump_sus: after a springboard bounce, holding up for the next frames turns
// the -14 jump into -16 (and plays the spring sound).
class JumpSustain final : public Actor {
public:
    explicit JumpSustain(Game& game);
    void init() override;

protected:
    void collide() override {}
    void step() override;
};

// The effect clip with that linkage name, or null for names without one.
std::unique_ptr<Actor> makeEffect(Game& game, std::string_view name);

} // namespace smf2
