// Enemies (filled in family by family).
#include "ObjectsInternal.h"

namespace smf2 {

std::unique_ptr<Actor> makeEnemy(Game& game, int graph)
{
    if (auto a = makeKoopa(game, graph)) return a;
    if (auto a = makeItem(game, graph)) return a;
    if (auto a = makePlatform(game, graph)) return a;
    if (auto a = makeChuck(game, graph)) return a;
    if (auto a = makePlant(game, graph)) return a;
    if (auto a = makeKoopa2(game, graph)) return a;
    if (auto a = makeCritter(game, graph)) return a;
    if (auto a = makeGoal(game, graph)) return a;
    if (auto a = makeCastle(game, graph)) return a;
    if (auto a = makeWater(game, graph)) return a;
    if (auto a = makePlatform2(game, graph)) return a;
    if (auto a = makeGhost(game, graph)) return a;
    if (auto a = makeSwitch(game, graph)) return a;
    if (auto a = makeSky(game, graph)) return a;
    if (auto a = makeBoss(game, graph)) return a;
    if (auto a = makeYoshi(game, graph)) return a;
    return nullptr;
}

} // namespace smf2
