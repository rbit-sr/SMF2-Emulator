// The object clips: tile graphics with a script (Tyle300+, attached when the
// layer streams them into view) and the clips scripts attach by name
// (shells, coins, fireballs, ...).
#pragma once

#include "Actor.h"

#include <memory>

namespace smf2 {

class Game;

// The clip for tile graphic `graph` (or a code-spawned "TyleN" clip when
// generated is true), or null if that graphic has no ported script.
std::unique_ptr<Actor> makeObject(Game& game, int graph, bool generated = false);

// As attached by Layer streaming (not generated).
inline std::unique_ptr<Entity> makeTileObject(Game& game, int graph)
{
    return makeObject(game, graph, false);
}

// Fireball: fire Mario's shot (_type 4).
class Fireball final : public Actor {
public:
    using Actor::Actor;
    void init() override;
    bool die(int type) override;

protected:
    void act() override;
    void step() override;
};

// Coin: the coin a fireball or Yoshi leaves behind. Not a tile object; it
// has no _type.
class Coin final : public Actor {
public:
    using Actor::Actor;
    void init() override;
    bool die(int type) override;
    bool eated(Entity& yoshi) override;
    void powerUp(Entity& mario) override;

protected:
    void act() override;
    void touch(Entity& obj) override;
    void step() override;
};

// Reserve_power_up dropped from the reserve box (item: 1 mushroom, 2 flower, 3 feather).
Actor* spawnReserveItem(Game& game, int item, double x, double y);

// Turn_box: a turn block spinning after a hit; passable until it stops,
// which it only does while nothing is inside it.
class TurnBox final : public Entity {
public:
    TurnBox(Game& game, Layer& parent, double x, double y);
    std::string_view clipName() const override { return "Turn_box"; }
    void init() override;
    void timeline() override;

private:
    void ai();
    Layer* parent_;
    int spawnX_ = 0;
    int spawnY_ = 0;
    int counter_ = 0; // Frame
};

// A child clip without a script that its owner moves around (Chain_link,
// Boo buddies, a cape, ...). Owned by Game like every clip; the owner keeps a
// Ref and removes it together with itself.
class Prop final : public Entity {
public:
    Prop(Game& game, std::string_view linkage) : Entity{game}, linkage_{linkage}
    {
        w = kUndef;
        h = kUndef;
    }
    std::string_view clipName() const override { return linkage_; }

private:
    std::string_view linkage_;
};

// attachMovie("Coin") on _root.level with Generated = true.
Coin* spawnCoin(Game& game, double x, double y);

} // namespace smf2
