// Behaviour tests for the SMF2 port, on small synthetic levels whose expected
// results can be worked out by hand from the ActionScript.
#include "common/Console.h"
#include "smf2/Entity.h"
#include "smf2/Game.h"
#include "smf2/Layer.h"
#include "smf2/LevelCode.h"
#include "smf2/LevelData.h"
#include "smf2/Mario.h"

#include <algorithm>
#include <functional>
#include <map>
#include <source_location>
#include <string>
#include <string_view>

using namespace smf2;

namespace {

int g_failures = 0;

// A failed check prints where it is: the line shows what was checked.
void check(bool ok, std::source_location where = std::source_location::current())
{
    if (ok) return;
    println("    FAILED {}:{}", where.file_name(), where.line());
    ++g_failures;
}

template <class A, class B>
void checkEq(const A& a, const B& b, std::source_location where = std::source_location::current())
{
    const auto va = static_cast<double>(a), vb = static_cast<double>(b);
    if (va == vb) return;
    println("    FAILED {}:{}: {} vs {}", where.file_name(), where.line(), va, vb);
    ++g_failures;
}

constexpr int kW = 40; // tiles
constexpr int kH = 15;
constexpr int kGroundRow = 13; // rows 13 and 14 are solid ground; its top is y = 260

// A flat level: solid ground, Mario entering at tile column 2.
LevelData flatLevel()
{
    LevelData d;
    d.layer1Param = {11, 0, kH * 20.0, kW * 20.0, 0, 0, 0, 1, 3}; // no BG, no music
    d.camParam = {1, 0, 0, kW * 10.0, kH * 10.0};
    d.entryParam = {{0, 40, 200, 1}};
    d.layer1.assign(kH, std::vector<int>(kW, 0));
    for (int r = kGroundRow; r < kH; ++r)
        for (int c = 0; c < kW; ++c) d.layer1[r][c] = 1;
    return d;
}

struct Harness {
    Game game;
    std::map<EventKind, int> seen;

    explicit Harness(const LevelData& level, int entryId = 0)
    {
        game.state.marioSuit = 1; // small Mario without Yoshi
        game.loadLevel(level, entryId);
    }

    void run(int frames, const Input& in = {})
    {
        for (int i = 0; i < frames; ++i) {
            game.step(in);
            for (const auto& e : game.events()) ++seen[e.kind];
        }
    }

    Entity& mario() { return *game.player(); }
};

double groundY() { return kGroundRow * 20.0 - 20; } // y of a standing small Mario

void testStandsOnGround()
{
    println("stands on the ground");
    Harness h{flatLevel()};
    h.run(30);
    check(dynamic_cast<MarioGround*>(&h.mario()) != nullptr);
    checkEq(h.mario().currentMode, 1);
    checkEq(h.mario().y, groundY());
    checkEq(h.mario().jump, 0);
    checkEq(h.mario().h, 20);
    check(h.game.running());
}

void testJumpApex()
{
    println("a one-frame jump rises 18+16+...+2 = 90px and lands again");
    Harness h{flatLevel()};
    h.run(10);
    Input up;
    up.up = true;
    h.run(1, up);
    double minY = h.mario().y;
    for (int i = 0; i < 40; ++i) {
        h.run(1);
        if (h.mario().y < minY) minY = h.mario().y;
    }
    checkEq(minY, groundY() - 90);
    checkEq(h.mario().y, groundY());
    checkEq(h.mario().jump, 0);
}

void testRunSpeed()
{
    println("accelerates by 1 per frame to a top speed of 6");
    Harness h{flatLevel()};
    h.run(5);
    Input right;
    right.right = true;
    h.run(3, right);
    checkEq(h.mario().spd, 3);
    h.run(10, right);
    checkEq(h.mario().spd, 6);
}

void testWallStopsMario()
{
    println("a solid wall stops Mario flush against it");
    LevelData d = flatLevel();
    d.layer1[11][10] = 1;
    d.layer1[12][10] = 1;
    Harness h{d};
    Input right;
    right.right = true;
    h.run(60, right);
    checkEq(h.mario().x + h.mario().w, 200); // wall's left face
    checkEq(h.mario().spd, 0);
}

void testCoinTile()
{
    println("walking through a coin tile collects it");
    LevelData d = flatLevel();
    d.layer1[12][6] = 3;
    Harness h{d};
    Input right;
    right.right = true;
    h.run(30, right);
    checkEq(h.game.state.coin, 1);
    checkEq(h.game.level()->mapAt(12, 6), 0);
}

void testQuestionBlock()
{
    println("hitting a ? block from below gives a coin, 10 points, and leaves a used block");
    LevelData d = flatLevel();
    d.layer1[9][2] = 56; // ? block with a coin, above the spawn point (rows 9 = y 180..200)
    Harness h{d};
    h.run(10);
    Input up;
    up.up = true;
    h.run(1, up);
    h.run(40);
    checkEq(h.game.state.coin, 1);
    checkEq(h.game.state.points, 10);
    checkEq(h.game.level()->graphAt(9, 2), 211);
    checkEq(h.game.level()->mapAt(9, 2), 1);
    check(h.seen[EventKind::Effect] > 0); // Combo_point "10"
}

void testPitDeath()
{
    println("falling into a pit kills Mario, and 100 frames later costs a life and ends the level");
    LevelData d = flatLevel();
    for (int c = 5; c < kW; ++c) {
        d.layer1[13][c] = 0;
        d.layer1[14][c] = 0;
    }
    Harness h{d};
    Input right;
    right.right = true;
    for (int i = 0; i < 200 && !dynamic_cast<MarioDead*>(&h.mario()); ++i) h.run(1, right);
    check(dynamic_cast<MarioDead*>(&h.mario()) != nullptr);
    checkEq(h.game.processes().size(), 1); // death empties the process list but for Mario_0
    checkEq(h.game.state.live, 5);
    check(h.game.running());
    h.run(120);
    checkEq(h.game.state.live, 4);
    check(!h.game.running());
    check(h.game.result().reason == LevelEnd::Death);
    check(h.game.player() == nullptr); // destroyed with the level; the camera must not dangle
    checkEq(h.seen[EventKind::LevelEnded], 1);
    checkEq(h.game.state.marioSuit, 1);
}

void testGameOver()
{
    println("dying on the last life is a game over");
    LevelData d = flatLevel();
    for (int c = 5; c < kW; ++c) {
        d.layer1[13][c] = 0;
        d.layer1[14][c] = 0;
    }
    Harness h{d};
    h.game.state.live = 1;
    Input right;
    right.right = true;
    h.run(250, right);
    check(h.game.result().reason == LevelEnd::GameOver);
    checkEq(h.game.state.live, 0);
}

void testReloadAfterEnd()
{
    println("loadLevel() after the end starts a fresh level, keeping score and lives");
    LevelData d = flatLevel();
    d.layer1[12][6] = 3;
    for (int c = 8; c < kW; ++c) {
        d.layer1[13][c] = 0;
        d.layer1[14][c] = 0;
    }
    Harness h{d};
    Input right;
    right.right = true;
    h.run(250, right);
    check(!h.game.running());
    checkEq(h.game.state.coin, 1);
    h.game.loadLevel(d);
    check(h.game.running());
    check(h.game.result().reason == LevelEnd::None);
    check(h.game.player() != nullptr);
    checkEq(h.game.level()->mapAt(12, 6), 3); // the coin is back: a reload starts from the data
    checkEq(h.game.state.coin, 1);
    checkEq(h.game.state.live, 4);
    h.run(10);
    checkEq(h.mario().y, groundY());
}

void testPipeToOtherLevel()
{
    println("ducking into a pipe exit plays the transition, then ends the level with the exit's target");
    LevelData a = flatLevel();
    a.layer1[12][3] = 53;                     // pipe exit marker in the row Mario stands in
    a.exitParam = {{3, 12, 4, 7, 1}};         // down-pipe -> level 7, entry 1
    a.entryParam = {{0, 3 * 20 - 7, 200, 1}}; // centre exactly on the marker's left edge
    Harness h{a};
    h.run(10);
    Input down;
    down.down = true;
    h.run(1, down);
    check(dynamic_cast<MarioTransition*>(&h.mario()) != nullptr);
    checkEq(h.mario().action, 4);
    check(h.game.running()); // still sinking into the pipe

    h.run(40);
    check(!h.game.running());
    check(h.game.result().reason == LevelEnd::Exit);
    checkEq(h.game.result().targetLevel, 7);
    checkEq(h.game.result().targetEntry, 1);

    // The host follows the exit by loading the target.
    LevelData b = flatLevel();
    b.entryParam = {{0, 40, 200, 1}, {0, 300, 200, 1}};
    h.game.loadLevel(b, h.game.result().targetEntry);
    h.run(10);
    check(h.game.running());
    check(dynamic_cast<MarioGround*>(&h.mario()) != nullptr);
    checkEq(h.mario().x, 300);
    checkEq(h.mario().y, groundY());
}

void testParsesLevelCode()
{
    println("parses an editor level code like Editor.Load() and the Custom clip");
    // 3x2 tiles (60 x 40 px) on both layers; one entrance; a right-pipe exit
    // (kind 6) at tile (2, 0) leading to entrance 0.
    const std::string code = "&Name&Desc&Author&Hello&"
                             "1,5,0,60,40,0,0,3,60,40,10,20,2,1,&"
                             "0,20,0,1,&"
                             "2,0,6,0,&"
                             "1,2,3,4,5,6,&"
                             "7,8,9,10,11,12,&";
    const auto d = parseLevelCode(code);
    check(d.has_value());
    if (!d) return;
    check(d->name == "Name");
    check(d->author == "Author");
    check(d->textBox == "Hello");
    checkEq(d->levelId, -1);
    checkEq(d->layer1Param.size(), 9);
    checkEq(d->layer1Param[0], 1);  // bg
    checkEq(d->layer1Param[2], 40); // height
    checkEq(d->layer1Param[3], 60); // width
    checkEq(d->layer1Param[7], 1);  // default layer
    checkEq(d->layer2Param[4], 10);
    checkEq(d->layer2Param[5], 20);
    checkEq(d->camParam[3], 30);
    checkEq(d->layer1.size(), 2);
    checkEq(d->layer1[1][2], 6);
    checkEq(d->layer1[0][2], 54); // the exit stamps a sideways pipe
    checkEq(d->layer2[1][0], 10);
    checkEq(d->entryParam.size(), 1);
    checkEq(d->entryParam[0][1], 20);
    checkEq(d->exitParam.size(), 1);
    checkEq(d->exitParam[0][2], 8);  // exit type of a right pipe
    checkEq(d->exitParam[0][3], -1); // same (custom) level
    check(!parseLevelCode("&too&few&").has_value());
}

void testLevelCodeExtend()
{
    println("grows and cuts a level at any side, keeping the rest in place");
    // Layer 1: 3 x 2 cells; layer 2: 3 x 2 at (10, 20); an entrance at (20, 0)
    // and an exit in cell (2, 0).
    auto l = parseLevelCodeExact("&N&D&A&M&1,5,0,60,40,0,0,3,60,40,10,20,2,1,&0,20,0,1,&2,0,6,0,&"
                                 "1,2,3,4,5,6,&7,8,9,10,11,12,&");
    check(l.has_value());
    if (!l) return;
    // A column and a row added at the left and top, a column cut at the right.
    l->extend(1, 1, 1, -1, 0);
    checkEq(l->width, 3);
    checkEq(l->height, 3);
    checkEq(l->header[3], 60.0);
    checkEq(l->header[4], 60.0);
    const std::vector<int> layer1{0, 0, 0, 0, 1, 2, 0, 4, 5};
    check(l->layer1 == layer1);
    checkEq(l->entrances[0][1], 40.0); // moved with the cells
    checkEq(l->entrances[0][2], 20.0);
    checkEq(l->exits.size(), 0);         // its cell was cut off
    checkEq(l->header[10], 30.0);        // layer 2 stays over the same cells
    checkEq(l->header[11], 40.0);
    // Layer 2: its left column cut; its offset keeps the rest where it was.
    l->extend(2, -1, 0, 0, 0);
    checkEq(l->width2, 2);
    const std::vector<int> layer2{8, 9, 11, 12};
    check(l->layer2 == layer2);
    checkEq(l->header[10], 50.0);
    checkEq(l->header[8], 40.0);
    // Never below one cell.
    l->extend(1, -5, -5, -5, -5);
    checkEq(l->width, 1);
    checkEq(l->height, 1);
}

void testLevelCodeRoundTrip()
{
    println("keeps a level code exactly for editing (parse, edit, write back)");
    const std::string code = "&Name&Desc&Author&Hello&"
                             "1,5,0,60,40,0,0,3,60,40,10,20,2,1,&"
                             "0,20,0,1,&"
                             "2,0,6,0,&"
                             "1,2,3,4,5,6,&"
                             "7,8,9,10,11,12,&";
    auto l = parseLevelCodeExact(code);
    check(l.has_value());
    if (!l) return;
    check(toString(*l) == code);
    checkEq(l->width, 3);
    checkEq(l->height, 2);
    checkEq(l->at(1, 2, 0), 3); // the exit is not stamped in
    checkEq(l->exits.size(), 1);
    checkEq(l->at(2, 0, 1), 10);

    // Custom backgrounds, blanks and fractions survive too.
    const std::string bg = "&N&D&A&M&a,b&c,d&1,5,0,40,20,0,0,3,40,20,0,0,2,1,&0,2.5,0,1,&&,7,&0,0,&";
    const auto b = parseLevelCodeExact(bg);
    check(b.has_value());
    if (b) {
        check(toString(*b) == bg);
        checkEq(b->at(1, 0, 0), -1);
    }

    // Growing keeps the top-left, empties the rest and updates the header.
    l->resize(1, 4, 3);
    checkEq(l->at(1, 2, 1), 6);
    checkEq(l->at(1, 3, 2), 0);
    checkEq(l->header[3], 80);
    checkEq(l->header[4], 60);
    const auto d = parseLevelCode(toString(*l));
    check(d.has_value());
    if (d) {
        checkEq(d->layer1.size(), 3);
        checkEq(d->layer1[1][2], 6);
    }

    const LevelCode fresh = newLevelCode(20, 10);
    const auto f = parseLevelCode(toString(fresh));
    check(f.has_value());
    if (f) {
        checkEq(f->layer1[9][0], 1);
        checkEq(f->entryParam.size(), 1);
        // Mario starts standing on the floor, not inside it (which kills him).
        smf2::Game game;
        game.setRecordEvents(false);
        game.loadLevel(*f, 0);
        for (int i = 0; i < 60 && game.running(); ++i) game.step(smf2::Input{});
        check(game.running());
        check(game.player() && game.player()->clipName() != "Mario_0");
    }
}

void testParsesRealLevelScript()
{
    println("parses the Level_<n> script format");
    const std::string src =
        "var _SafeStr_0 = 120;\n"
        "Layer_1_Param = new Array(1,2,40,60,0,0,0,1,3);\n"
        "Layer_2_Param = new Array(1,1,40,60,0,0,0,1,2);\n"
        "Cam_Param = new Array(1,0,0,30,20);\n"
        "Entry_Param = [[0,60,320,1],[0,2160,420,1]];\n"
        "Exit_Param = [[23,22,1,1,1]];\n"
        "_root.Text_Box = \"say \\\"hi\\\"\";\n"
        "Layer_1 = [[0,1,2],[3,4,5]];\n"
        "Layer_2 = [[0,0,0],[1,1,1]];\n"
        "_root.Build(this);\n";
    std::string err;
    auto d = parseLevelScript(src, &err);
    check(d.has_value());
    if (!d) {
        println("    error: {}", err);
        return;
    }
    checkEq(d->layer1Param.size(), 9);
    checkEq(d->layer1Param[3], 60);
    checkEq(d->camParam.size(), 5);
    checkEq(d->camParam[3], 30);
    check(d->hasLayer2());
    checkEq(d->layer2Param.size(), 9);
    checkEq(d->entryParam.size(), 2);
    checkEq(d->entryParam[1][1], 2160);
    checkEq(d->exitParam[0][2], 1);
    checkEq(d->layer1[1][2], 5);
    check(d->textBox == "say \"hi\"");
}

// The clips with that linkage name that are still on the level.
auto isLiveClip(std::string_view name)
{
    return [name](const auto& c) { return c->alive() && c->clipName() == name; };
}

int countClips(const Game& g, std::string_view name)
{
    return static_cast<int>(std::ranges::count_if(g.clips(), isLiveClip(name)));
}

const Entity* findClip(const Game& g, std::string_view name)
{
    const auto it = std::ranges::find_if(g.clips(), isLiveClip(name));
    return it == g.clips().end() ? nullptr : it->get();
}

void testStompGoomba()
{
    println("landing on a Goomba flips it over and bounces Mario");
    LevelData d = flatLevel();
    d.layer1[12][2] = 311; // right under Mario's entry point
    Harness h{d};
    h.run(2); // Mario enters right on top of it: the stomp is on the first frame
    const Entity* goomba = findClip(h.game, "tyle311");
    check(goomba != nullptr);
    if (goomba) checkEq(goomba->type, 3);
    check(h.mario().vit < 0);
    checkEq(h.mario().currentMode, 1); // not hurt
    checkEq(h.game.state.points, 0);   // flipping gives no points
}

void testStompKoopa()
{
    println("landing on a Koopa leaves a shell and a Koopa without one, for 100 points");
    LevelData d = flatLevel();
    d.layer1[12][2] = 308;
    Harness h{d};
    h.run(6);
    checkEq(countClips(h.game, "tyle308"), 0);
    checkEq(countClips(h.game, "tyle307"), 1);
    checkEq(countClips(h.game, "tyle312"), 1);
    checkEq(h.game.state.points, 100);
    checkEq(h.mario().currentMode, 1);
}

void testKoopaHurtsMario()
{
    println("walking into a Koopa shrinks... small Mario dies");
    LevelData d = flatLevel();
    d.layer1[12][8] = 308;
    Harness h{d};
    Input right;
    right.right = true;
    h.run(40, right);
    check(!h.game.running() || h.mario().currentMode == 0);
}

void testMushroom()
{
    println("a mushroom makes small Mario big (Mario_2) and gives 1000 points");
    LevelData d = flatLevel();
    d.layer1[12][6] = 303;
    Harness h{d};
    Input right;
    right.right = true;
    h.run(30, right);
    checkEq(h.game.state.marioSuit, 2);
    checkEq(h.game.state.points, 1000);
    checkEq(h.mario().currentMode, 2);
    checkEq(h.mario().h, 34);
    checkEq(countClips(h.game, "Tyle303"), 0);
}

void testComboResets()
{
    println("the combo counter resets when its Combo_point display disappears");
    LevelData d = flatLevel();
    d.layer1[12][2] = 308;
    Harness h{d};
    h.run(6);
    checkEq(h.game.state.combo, 1);
    h.run(30); // the "100" rises 30px at 2px per frame
    checkEq(h.game.state.combo, 0);
}

} // namespace

void testSwitchPalace()
{
    println("stomping the switch palace switch sets its block and ends the level");
    LevelData d = flatLevel();
    d.levelId = 16;        // a level from the game (Level_ID != -1)
    d.entryParam = {{0, 40, 100, 1}};
    d.layer1[11][2] = 374; // 40x40 at y 220, right under Mario; column 2 = colour 2
    Harness h{d};
    h.run(40);
    checkEq(h.game.state.switches[2], 64);
    check(h.game.running());
    h.run(200);
    check(!h.game.running());
    check(h.game.result().reason == LevelEnd::Goal);
    check(!h.game.result().secretExit);
}

void testVineClimb()
{
    println("holding up on a vine climbs it as Mario_11; X jumps off and landing walks again");
    LevelData d = flatLevel();
    for (int r = 3; r < kGroundRow; ++r) d.layer1[r][6] = 36;
    Harness h{d};
    Input right;
    right.right = true;
    for (int i = 0; i < 40 && h.mario().x < 6 * 20 - 3; ++i) h.run(1, right);
    Input up;
    up.up = true;
    h.run(3, up);
    check(findClip(h.game, "Mario_11") != nullptr);
    const double y0 = h.mario().y;
    h.run(10, up);
    checkEq(h.mario().y, y0 - 30); // 3px per frame
    const double y1 = h.mario().y;
    h.run(5); // let go: hangs still
    checkEq(h.mario().y, y1);
    check(findClip(h.game, "Mario_11") != nullptr);
    Input jump;
    jump.carry = true;
    h.run(1, jump);
    h.run(80);
    check(findClip(h.game, "Mario_1") != nullptr);
    checkEq(h.mario().y, groundY());
    check(h.game.running());
}

void testWallRun()
{
    println("running at full speed up a 45-degree ramp into a wall runs up it as Mario_51");
    LevelData d = flatLevel();
    d.layer1[kGroundRow - 1][20] = 37; // as in Level_3: the ramp sits on a 371 (no collision) cell
    d.layer1[kGroundRow][20] = 371;
    for (int r = 5; r < kGroundRow; ++r) d.layer1[r][21] = 1;
    Harness h{d};
    Input run;
    run.right = true;
    run.carry = true;
    int i = 0;
    for (; i < 100 && !findClip(h.game, "Mario_51"); ++i) h.run(1, run);
    check(findClip(h.game, "Mario_51") != nullptr);
    h.run(2, run);
    // Turned sideways against the wall face (x = 420) and running up it.
    checkEq(h.mario().w, 20);
    checkEq(h.mario().h, 14);
    checkEq(h.mario().x + h.mario().w, 21 * 20);
    const double y0 = h.mario().y;
    h.run(1, run);
    checkEq(h.mario().y, y0 - 6);
    for (i = 0; i < 60 && findClip(h.game, "Mario_51"); ++i) h.run(1, run);
    // Stepped over the top edge (row 5, y = 100) and walks on as Mario_1.
    check(findClip(h.game, "Mario_1") != nullptr);
    checkEq(h.mario().y, 5 * 20 - 20);
    checkEq(h.mario().h, 20);
    checkEq(h.mario().w, 14);
    check(h.game.running());
}

void testCapeFlight()
{
    println("cape Mario takes off after a run-up, flies as Mario_5 and lands as Mario_4");
    LevelData d = flatLevel();
    Game g;
    g.state.marioSuit = 4;
    g.loadLevel(d, 0);
    Input run;
    run.right = true;
    run.carry = true;
    for (int i = 0; i < 2; ++i) g.step(run);
    check(findClip(g, "Mario_4") != nullptr);
    check(findClip(g, "Mario_cape_1") != nullptr);
    for (int i = 0; i < 40; ++i) g.step(run); // full speed for more than 20 frames
    Input jump = run;
    jump.up = true;
    bool flew = false;
    for (int i = 0; i < 60 && !flew; ++i) {
        g.step(jump);
        flew = findClip(g, "Mario_5") != nullptr;
    }
    check(flew);
    check(findClip(g, "Mario_cape_1") == nullptr); // Mario_5 has no cape clip
    Input glide;
    glide.right = true;
    for (int i = 0; i < 80; ++i) g.step(glide); // letting go of X ends the flight
    check(findClip(g, "Mario_4") != nullptr);
    check(g.running());
}

void testYoshi()
{
    println("Mario starts on Yoshi, eats a Goomba with the tongue, gets off with X and back on");
    LevelData d = flatLevel();
    d.layer1[12][8] = 311; // a Goomba walking towards Mario
    Game g;
    g.state.marioSuit = 6; // small Mario riding Yoshi
    g.loadLevel(d, 0);
    g.step({});
    check(findClip(g, "Mario_6") != nullptr);
    const Entity* yoshi = findClip(g, "Tyle300");
    check(yoshi != nullptr);
    if (!yoshi) return;
    check(findClip(g, "tongue") != nullptr);

    for (int i = 0; i < 4; ++i) g.step({}); // let the Goomba come closer
    Input lick;
    lick.reserve = true;
    bool eaten = false;
    for (int i = 0; i < 40 && !eaten; ++i) {
        g.step(lick);
        eaten = countClips(g, "tyle311") == 0;
        lick.reserve = false;
        if (i % 16 == 15) lick.reserve = true; // stick it out again if it missed
    }
    check(eaten);
    check(g.running());

    Input off;
    off.carry = true;
    g.step(off);
    g.step({});
    g.step({});
    check(findClip(g, "Mario_1") != nullptr);
    checkEq(g.state.marioSuit, 1);
    yoshi = findClip(g, "Tyle300");
    check(yoshi != nullptr);

    // Fall back onto him: Mario is above Yoshi after the jump-off.
    bool on = false;
    for (int i = 0; i < 60 && !on; ++i) {
        g.step({});
        on = findClip(g, "Mario_6") != nullptr;
    }
    check(on);
    checkEq(g.state.marioSuit, 6);
}

int main()
{
    testStandsOnGround();
    testJumpApex();
    testRunSpeed();
    testWallStopsMario();
    testCoinTile();
    testQuestionBlock();
    testPitDeath();
    testGameOver();
    testReloadAfterEnd();
    testPipeToOtherLevel();
    testParsesLevelCode();
    testLevelCodeRoundTrip();
    testLevelCodeExtend();
    testParsesRealLevelScript();
    testStompGoomba();
    testStompKoopa();
    testKoopaHurtsMario();
    testMushroom();
    testComboResets();
    testSwitchPalace();
    testCapeFlight();
    testYoshi();
    testVineClimb();
    testWallRun();

    if (g_failures == 0) {
        println("\nall tests passed");
        return 0;
    }
    println("\n{} check(s) failed", g_failures);
    return 1;
}
