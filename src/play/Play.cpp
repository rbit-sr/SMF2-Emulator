// Playable build: the simulation in a GLFW window with the OpenGL renderer.
//
// usage: smf2_play [game-dir | scripts-dir] [level-id | level-code-file] [--fps N] [--assets DIR]
//                  [--hold KEYS] [--suit N]
//                  [--screenshot FILE.bmp FRAMES] [--collision] [--mute] [--volume 0-100]
//                  [--entrance N] [--skip SECONDS]
//                  [--record FILE.mp4] [--ffmpeg PATH]
//
// Without a level, the level code in levels/level.txt is played (if it
// exists), else Level_1. A level code is what the level editor exports.
//
// Keys: arrows move / jump / crouch, X carry, Space reserve item,
//       R restart from scratch (the level file is read again, so changes
//       saved since are picked up; suit, lives, coins and points are reset), C toggle the collision overlay, Escape quit,
//       + / - speed the game up / slow it down (x1/8 .. x16), M mute / unmute.
//
// Sound effects and music come from the MP3s in <assets>/sounds (see
// src/audio/Audio.h). --mute starts muted, --volume sets the volume in percent.
//
// The first argument is the game's scripts folder, or the folder of the game
// (its scripts/ is used), or a folder of versions of the game (SMF2/, with
// v2.1/ in it: the highest version is used; see common/GameDir.h). Default:
// SMF2/ in the project folder.
// --assets is the decompiled game folder with sprites/ and shapes/ (the
// highest version if it is a folder of versions; default: the same SMF2/). All of its
// graphics are packed into a texture atlas at startup, which is cached in
// cache/smf2_atlas.cache under the working directory and rebuilt only when the
// asset files change.
// --hold keeps keys held on top of the keyboard, as smf2_edit's trails do:
// left, right, up (jump), down and carry (X), joined by '+' to hold several
// ("right+up", "down+carry"; see smf2/HeldInput.h). A bare --hold (or
// --hold none) holds nothing but still counts for --record. --suit sets Mario's
// starting suit (1 small, 2 big, 3 fire, 4 cape).
//
// --screenshot runs FRAMES steps as fast as possible with no keyboard input
// (only --hold), saves what is on screen after the last one and quits: for
// comparing renderer changes. It plays no sound.
// --collision starts with the collision overlay on (as C toggles it).
// --skip runs the first SECONDS of play unseen, unheard and as fast as they
// go, with only the --hold keys held (the keyboard counts from then on), and
// goes on from there at the normal speed: to try a level from a point the held
// keys get to (smf2_edit's F5, from where its trails' window begins). R skips
// again.
// --entrance starts the level at entrance N instead of 0 (an exit into the
// level does the same; a number the level does not have means 0). R restarts
// there too.
//
// --record FILE writes a video of the play: every simulation step is one
// frame (960x720, at the simulation rate), rendered off screen and piped into
// ffmpeg (--ffmpeg, default ffmpeg.exe in the project folder) as H.264, with
// a sound track mixed from the game's sound events step by step (see
// Recorder; --volume applies, --mute does not). It stops, and the player
// quits, when the level is won (its goal is reached) or when the window is
// closed (there is no time limit: close the window to stop a level the held
// input cannot win). With --hold (any keys, or none) nothing needs a
// person, so the steps run as fast as the encoder takes them, with the
// speakers off; without it you play in real time and every step you play is
// recorded.
//
// The simulation runs at a fixed rate (default 26 steps/s, the SWF's frame rate) independent of the
// display refresh; rendering just shows the latest state.
#include "audio/Audio.h"
#include "common/Console.h"
#include "common/GameDir.h"
#include "common/Numbers.h"
#include "config/DefaultPaths.h"
#include "play/Recorder.h"
#include "render/GlRenderer.h"
#include "render/Screenshot.h"
#include "smf2/Game.h"
#include "smf2/HeldInput.h"
#include "smf2/LevelData.h"

#include <GL/glew.h>
#include <GLFW/glfw3.h>


#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>


namespace {

// The window, and the video --record makes: the stage at three times its size.
constexpr int kViewScale = 3;
constexpr int kViewWidth = smf2::kStageWidth * kViewScale;
constexpr int kViewHeight = smf2::kStageHeight * kViewScale;

smf2::Input readInput(GLFWwindow* w)
{
    auto down = [w](int key) { return glfwGetKey(w, key) == GLFW_PRESS; };
    smf2::Input in;
    in.left = down(GLFW_KEY_LEFT);
    in.right = down(GLFW_KEY_RIGHT);
    in.up = down(GLFW_KEY_UP);
    in.down = down(GLFW_KEY_DOWN);
    in.carry = down(GLFW_KEY_X);
    in.reserve = down(GLFW_KEY_SPACE);
    return in;
}

struct Session {
    std::filesystem::path scripts;
    int levelId = 1; // -1: the custom level (a level code)
    int entryId = 0;
    std::optional<smf2::LevelData> custom;
    long long loads = 0;      // levels loaded so far (each replaces the game's events)

    bool load(smf2::Game& game, int id, int entry)
    {
        if (id < 0) { // _root.Level_ID < 0: the Custom clip
            if (!custom) {
                smf2::eprintln("level {}: no custom level loaded", id);
                return false;
            }
            levelId = id;
            entryId = entry;
            game.loadLevel(*custom, entry);
            ++loads;
            return true;
        }
        std::string error;
        const auto data = smf2::loadLevelFromScripts(scripts, id, &error);
        if (!data) {
            smf2::eprintln("level {}: {}", id, error);
            return false;
        }
        levelId = id;
        entryId = entry;
        game.loadLevel(*data, entry);
        ++loads;
        return true;
    }

    bool loadCode(const std::filesystem::path& file)
    {
        std::string error;
        auto loaded = smf2::loadLevelCodeFile(file, &error);
        if (!loaded) { // keep the level loaded before, if any
            smf2::eprintln("{}: {}", file.string(), error);
            return false;
        }
        custom = std::move(loaded);
        smf2::println("Custom level \"{}\" by {}", custom->name, custom->author);
        levelId = -1;
        return true;
    }
};

// A number option's value; 0 if it is not a number.
template <class T>
T numberArg(std::string_view text)
{
    return smf2::parseNumber<T>(text).value_or(T{});
}

int run(std::span<const std::string_view> args)
{
    Session session;
    session.scripts = smf2::config::defaultGameDir();
    std::filesystem::path assets = smf2::config::defaultGameDir();
    double fps = smf2::kFrameRate;
    int positional = 0;
    std::optional<int> levelArg;
    std::filesystem::path levelFile;
    std::optional<smf2::Input> hold; // --hold
    int suit = 0;
    std::filesystem::path shotFile;
    long long shotFrames = 0;
    bool mute = false;
    double volume = 100;
    std::filesystem::path recordFile;
    std::filesystem::path ffmpeg = smf2::config::defaultFfmpeg();
    bool collisionOverlay = false;
    int startEntrance = 0;
    double skipSeconds = 0;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        const bool hasValue = i + 1 < args.size();
        if (arg == "--record" && hasValue) {
            recordFile = args[++i];
        } else if (arg == "--ffmpeg" && hasValue) {
            ffmpeg = args[++i];
        } else if (arg == "--mute") {
            mute = true;
        } else if (arg == "--skip" && hasValue) {
            skipSeconds = std::max(0.0, numberArg<double>(args[++i]));
        } else if (arg == "--entrance" && hasValue) {
            startEntrance = std::max(0, numberArg<int>(args[++i]));
        } else if (arg == "--collision") {
            collisionOverlay = true;
        } else if (arg == "--volume" && hasValue) {
            volume = std::clamp(numberArg<double>(args[++i]), 0.0, 100.0);
        } else if (arg == "--hold") {
            // no keys after it (the end, or another option next): hold nothing
            const bool bare = !hasValue || args[i + 1].starts_with("--");
            const std::string_view keys = bare ? "none" : args[++i];
            hold = smf2::parseHeld(keys);
            if (!hold) {
                smf2::eprintln("--hold {}: keys are left, right, up, down and carry, joined by '+' (or none)", keys);
                return 1;
            }
        } else if (arg == "--screenshot" && i + 2 < args.size()) {
            shotFile = args[++i];
            shotFrames = std::max(0LL, numberArg<long long>(args[++i]));
        } else if (arg == "--suit" && hasValue) {
            suit = numberArg<int>(args[++i]);
        } else if (arg == "--fps" && hasValue) {
            fps = std::max(1.0, numberArg<double>(args[++i]));
        } else if (arg == "--assets" && hasValue) {
            assets = args[++i];
        } else if (positional == 0) {
            session.scripts = arg;
            ++positional;
        } else {
            if (const auto id = smf2::parseNumber<int>(arg)) levelArg = *id;
            else levelFile = arg;
            ++positional;
        }
    }
    session.scripts = smf2::findScriptsDir(session.scripts);
    assets = smf2::findGameDir(assets);
    if (!levelArg) {
        if (const auto standard = smf2::config::defaultLevelFile(); levelFile.empty() && std::filesystem::exists(standard))
            levelFile = standard;
        if (!levelFile.empty() && !session.loadCode(levelFile)) return 1;
    } else {
        session.levelId = *levelArg;
    }

    if (!glfwInit()) {
        smf2::eprintln("glfwInit failed");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    GLFWwindow* window = glfwCreateWindow(kViewWidth, kViewHeight, "SMF2", nullptr, nullptr);
    if (!window) {
        smf2::eprintln("could not create an OpenGL 3.3 window");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    const bool recordFast = !recordFile.empty() && hold.has_value(); // nothing to wait for
    glfwSwapInterval(recordFast ? 0 : 1);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        smf2::eprintln("glewInit failed");
        glfwTerminate();
        return 1;
    }
    glGetError(); // glewInit can leave a harmless GL_INVALID_ENUM on core profiles

    int exitCode = 0;
    {
        smf2::render::GlRenderer renderer{assets, smf2::config::kAtlasCache};
        renderer.setShowCollision(collisionOverlay);
        if (!renderer.atlasReport().empty()) smf2::println("{}", renderer.atlasReport());
        if (!renderer.hasSprites())
            smf2::eprintln("no sprites under {}/sprites: showing the collision view", assets.string());
        smf2::play::Recorder recorder{kViewWidth, kViewHeight};
        if (!recordFile.empty()) {
            if (!recorder.start(ffmpeg, recordFile, fps, assets, static_cast<float>(volume / 100))) return 1;
            smf2::println("Recording to {}{}", recordFile.string(), recordFast ? " (as fast as it goes: --hold)" : "");
        }
        // No sound for screenshots or fast recordings (nor a device opened for them).
        std::unique_ptr<smf2::audio::Audio> audio;
        if (shotFile.empty() && !recordFast) {
            audio = std::make_unique<smf2::audio::Audio>(assets);
            smf2::println("{}", audio->report());
            audio->setVolume(static_cast<float>(volume / 100));
            audio->setMuted(mute);
        }
        smf2::Game game;
        if (suit > 0) game.state.marioSuit = suit;
        // The events of the last step or level load, to the speakers (and the
        // recording's sound track).
        const auto hear = [&] {
            if (audio) audio->handle(game.events());
            recorder.hear(game.events());
        };
        const smf2::GameState startState = game.state;
        const int startLevel = session.levelId;
        if (!session.load(game, session.levelId, startEntrance)) {
            exitCode = 1;
        }
        hear();
        // --skip: the steps still to run unseen (again after R).
        const long long skipSteps = std::llround(skipSeconds * fps);
        long long skipLeft = skipSteps;
        // R: back to how the game started, with the level file read again.
        const auto restart = [&] {
            if (startLevel < 0 && !levelFile.empty() && !session.loadCode(levelFile))
                smf2::eprintln("keeping the level as it was");
            game.state = startState;
            if (audio) audio->stopAll();
            recorder.stopSounds();
            if (!session.load(game, startLevel, startEntrance)) exitCode = 1;
            hear();
            skipLeft = skipSteps;
            smf2::println("Restarted.");
        };

        // After a step: a level that ended goes on as the game would (the next
        // level, or the same one again).
        const auto afterStep = [&] {
            if (game.running()) return;
            const long long loadsBefore = session.loads;
            const smf2::LevelResult r = game.result();
            switch (r.reason) {
            case smf2::LevelEnd::Exit:
                if (!session.load(game, r.targetLevel, r.targetEntry)) exitCode = 1;
                break;
            case smf2::LevelEnd::Death:
                // No world map: retry the level (past the midway gate if it was passed).
                session.load(game, session.levelId, r.targetLevel == session.levelId ? r.targetEntry : 0);
                break;
            case smf2::LevelEnd::Goal:
                // No world map: go on with the next level number, else replay this one.
                smf2::println("Level {} cleared{}.", session.levelId, r.secretExit ? " (secret exit)" : "");
                if (session.levelId < 0 || !session.load(game, session.levelId + 1, 0))
                    session.load(game, session.levelId, 0);
                break;
            case smf2::LevelEnd::GameComplete:
                smf2::println("The end. Points: {}", game.state.points);
                game.state = smf2::GameState{};
                session.load(game, session.levelId, 0);
                break;
            case smf2::LevelEnd::GameOver:
                smf2::println("Game over. Points: {}", game.state.points);
                game.state = smf2::GameState{};
                session.load(game, session.levelId, 0);
                break;
            case smf2::LevelEnd::None:
                break;
            }
            if (session.loads != loadsBefore) hear(); // the new level's music
        };

        const double dt = 1.0 / fps;
        double accumulator = 0;
        double previous = glfwGetTime();
        double nextTitle = 0;
        bool restartHeld = false;
        bool collisionHeld = false;
        bool muteHeld = false;
        // Game speed: a power of two, from 1/8 to 16 times the normal rate.
        int speedLog2 = 0;
        bool fasterHeld = false;
        bool slowerHeld = false;
        const bool shooting = !shotFile.empty();
        long long steps = 0;

        while (exitCode == 0 && !glfwWindowShouldClose(window)) {
            glfwPollEvents();
            if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, GLFW_TRUE);

            const bool restartKey = glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
            if (restartKey && !restartHeld) {
                restart();
                accumulator = 0;
            }
            restartHeld = restartKey;

            const bool collision = glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS;
            if (collision && !collisionHeld) renderer.setShowCollision(!renderer.showCollision());
            collisionHeld = collision;

            const bool muteKey = glfwGetKey(window, GLFW_KEY_M) == GLFW_PRESS;
            if (muteKey && !muteHeld && audio) {
                audio->setMuted(!audio->muted());
                nextTitle = 0;
            }
            muteHeld = muteKey;

            auto pressed = [window](int a, int b) {
                return glfwGetKey(window, a) == GLFW_PRESS || glfwGetKey(window, b) == GLFW_PRESS;
            };
            const bool faster = pressed(GLFW_KEY_EQUAL, GLFW_KEY_KP_ADD); // '+' shares its key with '='
            const bool slower = pressed(GLFW_KEY_MINUS, GLFW_KEY_KP_SUBTRACT);
            if (faster && !fasterHeld) speedLog2 = std::min(speedLog2 + 1, 4);
            if (slower && !slowerHeld) speedLog2 = std::max(speedLog2 - 1, -3);
            if ((faster && !fasterHeld) || (slower && !slowerHeld)) nextTitle = 0; // show it at once
            fasterHeld = faster;
            slowerHeld = slower;
            const double speed = std::ldexp(1.0, speedLog2);

            if (skipLeft > 0) {
                // --skip: steps as fast as they go, a slice at a time so the
                // window stays responsive; nothing drawn, and of the sound only
                // the music goes on (the steps' sound effects are dropped).
                const double sliceEnd = glfwGetTime() + 1.0 / 30;
                while (skipLeft > 0 && exitCode == 0 && glfwGetTime() < sliceEnd) {
                    --skipLeft;
                    ++steps;
                    game.step(hold ? *hold : smf2::Input{});
                    afterStep();
                }
                glClearColor(0, 0, 0, 1);
                glClear(GL_COLOR_BUFFER_BIT);
                glfwSwapBuffers(window);
                const std::string title = std::format("SMF2  -  skipping to {:.1f} s ({:.0f}%)", skipSeconds,
                                                      100.0 * static_cast<double>(skipSteps - skipLeft) / skipSteps);
                glfwSetWindowTitle(window, title.c_str());
                accumulator = 0;
                previous = glfwGetTime();
                nextTitle = 0;
                continue;
            }

            const double now = glfwGetTime();
            accumulator += std::min(now - previous, 0.25) * speed; // don't spiral after a stall
            previous = now;
            if (shooting) accumulator = steps < shotFrames ? dt : 0; // one step per frame drawn
            if (recordFast) accumulator = dt;
            if (recorder.recording()) speedLog2 = 0; // the video runs at the simulation rate
            while (accumulator >= dt) {
                accumulator -= dt;
                ++steps;
                smf2::Input in = shooting ? smf2::Input{} : readInput(window);
                if (hold) in = smf2::withHeld(in, *hold);
                game.step(in);
                hear();
                if (recorder.recording()) {
                    recorder.frame(renderer, game);
                    const smf2::LevelEnd end = game.running() ? smf2::LevelEnd::None : game.result().reason;
                    const bool won = end == smf2::LevelEnd::Goal || end == smf2::LevelEnd::GameComplete;
                    if (won || !recorder.recording()) {
                        if (won) smf2::println("Level won after {:.1f} s.", recorder.seconds());
                        if (!recorder.finish()) exitCode = 1;
                        glfwSetWindowShouldClose(window, GLFW_TRUE);
                        break;
                    }
                    if (recorder.frames() % std::max(1LL, std::llround(fps * 10)) == 0) // every 10 s of video
                        smf2::println("  {:.0f} s recorded", recorder.seconds());
                }

                afterStep();
                if (exitCode != 0) break;
            }

            int fbw = 0, fbh = 0;
            glfwGetFramebufferSize(window, &fbw, &fbh);
            if (fbw > 0 && fbh > 0) renderer.draw(game, fbw, fbh);
            if (shooting && steps >= shotFrames) {
                if (!smf2::render::saveBackBuffer(shotFile, fbw, fbh)) {
                    smf2::eprintln("could not write {}", shotFile.string());
                    exitCode = 1;
                }
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
            glfwSwapBuffers(window);

            if (now >= nextTitle) { // the HUD, until there is text rendering
                const std::string name =
                    session.levelId < 0 ? session.custom->name : std::format("level {}", session.levelId);
                const std::string speedText = speedLog2 > 0   ? std::format("   speed x{}", 1 << speedLog2)
                                              : speedLog2 < 0 ? std::format("   speed x1/{}", 1 << -speedLog2)
                                                              : std::string{};
                const std::string title =
                    std::format("SMF2  -  {}   coins {}   points {}   lives {}{}{}", name, game.state.coin,
                                game.state.points, game.state.live, speedText, audio && audio->muted() ? "   (muted)" : "");
                glfwSetWindowTitle(window, title.c_str());
                nextTitle = now + 0.25;
            }
        }
    } // renderer is destroyed while the context is still current

    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}

} // namespace

int main(int argc, char** argv)
{
    try {
        const std::vector<std::string_view> args(argv + 1, argv + argc);
        return run(args);
    } catch (const std::exception& e) {
        smf2::eprintln("error: {}", e.what());
        return 1;
    }
}
