// Factories of the object families, one per source file.
#pragma once

#include "Actor.h"

#include <memory>

namespace smf2 {

class Game;

// Each returns null if graph is not one of its objects.
std::unique_ptr<Actor> makeEnemy(Game& game, int graph);
std::unique_ptr<Actor> makeKoopa(Game& game, int graph); // Koopas.cpp
std::unique_ptr<Actor> makeItem(Game& game, int graph);  // Items.cpp
std::unique_ptr<Actor> makePlatform(Game& game, int graph); // Platforms.cpp
std::unique_ptr<Actor> makeChuck(Game& game, int graph);    // Chucks.cpp
std::unique_ptr<Actor> makePlant(Game& game, int graph);    // Plants.cpp
std::unique_ptr<Actor> makeKoopa2(Game& game, int graph);   // Koopas2.cpp
std::unique_ptr<Actor> makeCritter(Game& game, int graph);  // Critters.cpp
std::unique_ptr<Actor> makeGoal(Game& game, int graph);     // Goals.cpp
std::unique_ptr<Actor> makeCastle(Game& game, int graph);   // Castle.cpp
std::unique_ptr<Actor> makeWater(Game& game, int graph);    // Water.cpp
std::unique_ptr<Actor> makePlatform2(Game& game, int graph); // Platforms2.cpp
std::unique_ptr<Actor> makeGhost(Game& game, int graph);    // Ghosts.cpp
std::unique_ptr<Actor> makeSwitch(Game& game, int graph);   // Switch.cpp
std::unique_ptr<Actor> makeSky(Game& game, int graph);      // Sky.cpp
std::unique_ptr<Actor> makeBoss(Game& game, int graph);     // Bosses.cpp
std::unique_ptr<Actor> makeYoshi(Game& game, int graph);    // Yoshi.cpp

// tyle342 with Mode_ai 1 (the big one) and its floor Side, Generated = true;
// its fields are set, its init() has not run yet.
std::unique_ptr<Actor> makeBigEerie(Game& game, double side);

// Football: kicked by tyle323; bounces at random heights (_type 10).
class Football final : public Actor {
public:
    using Actor::Actor;
    void init() override;
    bool die(int type) override;
    bool eated(Entity& eater) override;

protected:
    void act() override;
    void deadAct() override;
    void touch(Entity& obj) override;
    void step() override;
};

// Baseball: thrown by tyle323; flies straight, no tile collision.
class Baseball final : public Actor {
public:
    using Actor::Actor;
    void init() override;
    bool die(int type) override;

protected:
    void act() override;
    void collide() override {}
    void touch(Entity& obj) override;
    void step() override;

private:
    int counter_ = 0; // Frame
};

} // namespace smf2
