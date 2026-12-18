// smf2_edit: a level editor for SMF2 level codes (the text in level.txt).
//
// usage: smf2_edit [level-file] [--assets DIR]
//                  [--hold KEYS] [--window FROM TO]
//                  [--screenshot FILE.bmp] [--tab 0|1|2] [--trails] [--trail-lines]
//
// --hold sets the keys held for Play and the trails (left, right, up, down,
// carry, joined by '+', as smf2_play --hold); --window the trails' time window
// in seconds. --screenshot draws a few frames (and waits for the
// trails), saves the window as a BMP and quits; --tab opens the right panel on
// Tiles (0), Objects (1) or Level (2); --trails starts with the trails shown
// (they are off at first; T or the Trails button shows them), --trail-lines
// with them drawn as lines. For checking changes to the editor.
//
// Not a clone of the game's own editor: a big zoomable level view on the left,
// the tiles, objects and level settings on the right.
//
// Mouse (level view)
//   left: draw with the current tool       right: erase with it
//   middle drag, Space + left drag, or W A S D (Shift: faster): pan
//   wheel: zoom around the cursor
//   Alt + left: pick the graphic under the cursor
// Tools
//   B pencil   R rectangle   F fill (connected cells of one graphic)
//   M select: drag to mark a region of the layer (tiles and objects, and the
//              exits on them), drag inside it to move it (Ctrl: a copy of
//              it). Ctrl+C / Ctrl+X / Ctrl+V copy, cut and paste it (at the
//              cursor), Delete clears it, Ctrl+A marks the whole layer;
//              Escape or right-click: none. Empty cells moved or pasted leave
//              what is under them.
//   I pick     E entrances and exits: click one to select it (and drag it),
//              click elsewhere to move the selected one there, Shift+click to
//              add an entrance, right-click one to delete it. Entrances snap to
//              half tiles (Mario at a tile's left edge or in the middle of a
//              two-tile pipe); hold Ctrl to place them to the pixel. The Level
//              tab lists them with their exact x and y, how Mario arrives at
//              each entrance, which way he faces,
//              which entrance Play (F5) and the trails start from ("Test
//              here"), which becomes entrance 0 where the level starts, and
//              the entrance each exit (door or pipe) leads to.
// Keys
//   L switch layer 1 / 2       H show or hide the other layer   G grid
//   Home: fit the level        Ctrl+Z / Ctrl+Y (Ctrl+Shift+Z): undo / redo
//   Ctrl+N new  Ctrl+O open  Ctrl+S save  Ctrl+Shift+S save as
//   F5: play it in smf2_play (the level as it is now; nothing is saved), from
//       where the trails' time window begins if the trails are shown
//   Shift+F5: play with Mario starting at the cursor
//   [ / ]: previous / next graphic in the palette
//   T: trails on / off    Left / Right (Shift: 5 s): move the trails' time window
//   V: trails as hitboxes (one per frame) or as lines (the hitbox centre's path)
//
// Hold (toolbar): a menu of the keys held down for Play and the trails.
//
// Trails: the level as it is now runs in the background with the Hold input
// held (and the Suit), and the paths of Mario (white), the enemies (warm
// colours) and the moving platforms (cyan) in a time window are drawn over it,
// older parts fainter, with where Mario was hit and died. The timeline under
// the level sets the window, and F5 plays from where it begins: the run up to
// there goes by unseen in smf2_play as fast as it can, holding the Hold keys
// (smf2_play --skip), then it plays at the normal speed with the keyboard.
// Things only move once Mario is near, as in the game.
//
// Blocks that release something when hit (? blocks, bricks, switch blocks)
// show it over the block. Switch blocks (tiles 62-65, and their outlines
// 254-257, which behave the same) are drawn as the dotted outlines a level
// starts with; the small block in their corner is what they become once the
// level's switch-palace block is pressed.
//
// Some objects act differently by the column they are in (even or odd, or the
// column mod 3 or 4): they show the variant they have where they are, by their
// picture or a mark on the cell (cw / ccw: turning direction, <> / ^v: moving
// sideways or up and down, a feather: a caped Super Koopa, ...), and the status
// bar says what the object under the cursor, or the one about to be placed
// there, does in that column.
//
// Levels are kept exactly as their code (smf2::LevelCode): saving writes back
// everything that was loaded, exits and all.
#include <windows.h> // before GLFW's native header, which includes it too (NOMINMAX: CMakeLists.txt)

#include "common/Console.h"
#include "common/GameDir.h"
#include "common/Numbers.h"
#include "config/DefaultPaths.h"
#include "editor/Font.h"
#include "editor/Look.h"
#include "editor/Palette.h"
#include "editor/Platform.h"
#include "editor/Trails.h"
#include "editor/Variants.h"
#include "render/GlRenderer.h"
#include "render/Screenshot.h"
#include "smf2/Game.h"
#include "smf2/HeldInput.h"
#include "smf2/Layer.h"
#include "smf2/LevelCode.h"
#include "smf2/LevelData.h"
#include "smf2/TileTables.h"
#include "smf2/Tiles.h"

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h> // GLFW_EXPOSE_NATIVE_WIN32 comes from CMakeLists.txt

#include <commdlg.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <deque>
#include <exception>
#include <filesystem>
#include <format>
#include <functional>
#include <future>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace smf2::editor {
namespace {

using smf2::LevelCode;

constexpr double kFps = smf2::kFrameRate; // as a double: the editor works in seconds
constexpr int kLastMusic = 18; // music1 .. music18 (the game's songloop table)

// ---------------------------------------------------------------------------
// Mouse and keyboard, gathered by the GLFW callbacks and used once per frame
// ---------------------------------------------------------------------------

struct KeyPress {
    int key, mods;
};

struct UiInput {
    double mx = 0, my = 0;
    std::array<bool, 3> down{};
    std::array<bool, 3> pressed{};
    std::array<bool, 3> released{};
    double scroll = 0;
    std::string typed;
    std::vector<KeyPress> keys;
    int mods = 0;
} g_ui;

void onMouseButton(GLFWwindow*, int button, int action, int mods)
{
    if (button < 0 || button > 2) return;
    const auto b = static_cast<size_t>(button);
    if (action == GLFW_PRESS) {
        g_ui.down[b] = true;
        g_ui.pressed[b] = true;
    } else if (action == GLFW_RELEASE) {
        g_ui.down[b] = false;
        g_ui.released[b] = true;
    }
    g_ui.mods = mods;
}

void onScroll(GLFWwindow*, double, double dy) { g_ui.scroll += dy; }

void onChar(GLFWwindow*, unsigned cp)
{
    if (cp >= 32 && cp < 127 && cp != '&') g_ui.typed += static_cast<char>(cp); // '&' separates the code's fields
}

void onKey(GLFWwindow*, int key, int, int action, int mods)
{
    if (action == GLFW_PRESS || action == GLFW_REPEAT) g_ui.keys.push_back({key, mods});
    g_ui.mods = mods;
}

// ---------------------------------------------------------------------------
// The editor
// ---------------------------------------------------------------------------

enum class Tool { Pencil, Rect, Fill, Pick, Entrance, Select };

constexpr std::array<std::string_view, 4> kSuitNames{"small", "big", "fire", "cape"}; // suits 1..4

class Editor {
public:
    Editor(GLFWwindow* window, Renderer& renderer, Font& font)
        : window_{window}, r_{renderer}, font_{font}, tiles_{tileGroups(r_)}, objects_{objectGroups(r_)}
    {
        for (const auto* groups : {&tiles_, &objects_})
            std::ranges::copy_if(*groups | std::views::transform(&Group::graphics) | std::views::join,
                                 std::back_inserter(order_), [](int g) { return g >= 0; });
    }

    bool open(const fs::path& file, bool quiet = false)
    {
        const auto text = readText(file);
        std::string err = "cannot read the file";
        std::optional<LevelCode> level;
        if (text) level = smf2::parseLevelCodeExact(*text, &err);
        if (!level) {
            if (!quiet) ask(window_, std::format("{}:\n{}", file.string(), err), MB_OK | MB_ICONWARNING);
            return false;
        }
        level_ = std::move(*level);
        for (auto& e : level_.entrances)
            if (e[3] < 0) e[3] = kFaceLeft; // written by earlier versions of this editor
        file_ = file;
        afterLoad();
        flash(std::format("Opened {}", file.string()));
        return true;
    }

    void newLevel()
    {
        level_ = smf2::newLevelCode(100, 30);
        file_.clear();
        afterLoad();
        flash("New level");
    }

    bool confirmDiscard()
    {
        if (!dirty_) return true;
        const int a = ask(window_, "Save the changes to this level first?", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (a == IDCANCEL) return false;
        if (a == IDYES) return save(false);
        return true;
    }

    void setTab(int t) { tab_ = std::clamp(t, 0, 2); }
    void setHold(const smf2::Input& keys) { hold_ = keys; }
    void setWindow(double t0, double t1)
    {
        t0_ = std::max(0.0, t0);
        t1_ = std::max(t0_ + 0.2, t1);
    }
    void setTrails(bool on) { trails_ = on; }
    void setTrailLines(bool on) { trailLines_ = on; }
    bool trailsPending() const { return trails_ && (job_.valid() || !run_); }

    void frame(int W, int H)
    {
        W_ = W;
        H_ = H;
        layout();
        tick_ = static_cast<long long>(glfwGetTime() * kFps);
        hoverText_.clear();
        handleKeys();
        const double now = glfwGetTime();
        panWithKeys(std::min(now - lastFrame_, 0.1));
        lastFrame_ = now;
        updateTrails();
        r_.beginCanvas(W, H, kBack);
        drawLevelView();
        drawTimeline();
        drawToolbar();
        drawPanel();
        drawStatus();
        drawHoldMenu(); // over everything
        r_.endCanvas();
        // Clicks are handled by whatever was under the mouse this frame.
        g_ui.pressed = {};
        g_ui.released = {};
        g_ui.scroll = 0;
        g_ui.typed.clear();
        g_ui.keys.clear();
        updateTitle();
    }

private:
    // A region of a layer's cells, and cells copied out of one (Select tool).
    struct Region {
        int layer = 1, c0 = 0, r0 = 0, cols = 0, rows = 0;
        bool contains(int c, int r) const { return c >= c0 && r >= r0 && c < c0 + cols && r < r0 + rows; }
    };
    struct Clip {
        int cols = 0, rows = 0;
        std::vector<int> cells;                       // row-major; 0: empty (leaves what is under it)
        std::vector<std::array<double, 4>> exits;     // layer 1's, relative to the top-left cell
    };

    // --- Layout --------------------------------------------------------------
    static constexpr int kPanelW = 440, kToolbarH = 44, kStatusH = 26, kTabsH = 40, kTimelineH = 72;

    struct Rect {
        float x, y, w, h;
        bool contains(double px, double py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    };

    void layout()
    {
        const float tl = trails_ ? static_cast<float>(kTimelineH) : 0.0f;
        view_ = {0, toolbarH_, static_cast<float>(W_ - kPanelW), static_cast<float>(H_ - kStatusH) - toolbarH_ - tl};
        timeline_ = {0, view_.y + view_.h, view_.w, tl};
        panel_ = {static_cast<float>(W_ - kPanelW), 0, kPanelW, static_cast<float>(H_ - kStatusH)};
    }

    // --- Level state -----------------------------------------------------------
    void afterLoad()
    {
        undo_.clear();
        redo_.clear();
        dirty_ = false;
        layer_ = 1;
        if (level_.width2 <= 0 || level_.height2 <= 0) layer_ = 1;
        fitPending_ = true;
        focus_.clear();
    }

    void snapshot()
    {
        undo_.push_back(level_);
        if (undo_.size() > 300) undo_.pop_front();
        redo_.clear();
        dirty_ = true;
    }

    void undo()
    {
        if (undo_.empty()) return flash("Nothing to undo");
        redo_.push_back(std::move(level_));
        level_ = std::move(undo_.back());
        undo_.pop_back();
        dirty_ = true;
        flash("Undone");
    }

    void redo()
    {
        if (redo_.empty()) return flash("Nothing to redo");
        undo_.push_back(std::move(level_));
        level_ = std::move(redo_.back());
        redo_.pop_back();
        dirty_ = true;
        flash("Redone");
    }

    bool save(bool as)
    {
        fs::path target = file_;
        if (as || target.empty()) {
            const auto chosen = fileDialog(window_, true, file_.empty() ? smf2::config::defaultLevelFile() : file_);
            if (!chosen) return false;
            target = *chosen;
        }
        if (!writeText(target, smf2::toString(level_))) {
            ask(window_, std::format("Could not write {}", target.string()), MB_OK | MB_ICONWARNING);
            return false;
        }
        file_ = target;
        dirty_ = false;
        flash(std::format("Saved {}", target.string()));
        return true;
    }

    void play(bool fromCursor)
    {
        LevelCode copy = level_;
        size_t entrance = testEntrance_ < copy.entrances.size() ? testEntrance_ : 0;
        if (fromCursor) {
            const auto pos = entrancePosAt(g_ui.mx, g_ui.my);
            if (!pos) return flash("Point at a cell in the level to start there");
            placeEntrance(copy, 0, *pos);
            copy.entrances[0][0] = 0; // standing
            entrance = 0;
        }
        const fs::path tmp = fs::temp_directory_path() / "smf2_edit_play.txt";
        if (!writeText(tmp, smf2::toString(copy))) return flash(std::format("Could not write {}", tmp.string()));
        std::vector<std::wstring> args{smf2::config::defaultGameDir().wstring(), tmp.wstring()};
        if (smf2::anyHeld(hold_)) {
            args.emplace_back(L"--hold");
            args.push_back(fs::path{smf2::heldName(hold_)}.wstring());
        }
        if (suit_ != 1) {
            args.emplace_back(L"--suit");
            args.push_back(std::format(L"{}", suit_));
        }
        if (entrance != 0) {
            args.emplace_back(L"--entrance");
            args.push_back(std::format(L"{}", entrance));
        }
        // From where the trails' window begins: the same run up to there, unseen.
        const double skip = !fromCursor && trails_ ? t0_ : 0;
        if (skip > 0) {
            args.emplace_back(L"--skip");
            args.push_back(std::format(L"{:g}", skip));
        }
        if (!launch(exeDir() / "smf2_play.exe", args)) return flash("Could not start smf2_play.exe");
        const std::string from = fromCursor ? " from the cursor"
                                 : entrance ? std::format(" from entrance {}", entrance)
                                            : std::string{};
        const std::string holding =
            smf2::anyHeld(hold_) ? std::format(", holding {}", smf2::heldName(hold_)) : std::string{};
        flash(std::format("Playing{}{}{}", from, skip > 0 ? std::format(" from {}", seconds(skip)) : std::string{},
                          holding));
    }

    void flash(std::string text)
    {
        message_ = std::move(text);
        messageUntil_ = glfwGetTime() + 4;
    }

    void updateTitle()
    {
        std::string t = std::format("SMF2 level editor - {} - {}{}", level_.name.empty() ? "(no name)" : level_.name,
                                    file_.empty() ? "not saved yet" : file_.string(), dirty_ ? " *" : "");
        if (t != title_) {
            title_ = t;
            glfwSetWindowTitle(window_, t.c_str());
        }
    }

    // --- Coordinates -----------------------------------------------------------
    double layerOffX(int n) const { return n == 2 && level_.header.size() > 10 ? level_.header[10] : 0; }
    double layerOffY(int n) const { return n == 2 && level_.header.size() > 11 ? level_.header[11] : 0; }
    float sx(double lx) const { return static_cast<float>(view_.x + (lx - viewX_) * zoom_); }
    float sy(double ly) const { return static_cast<float>(view_.y + (ly - viewY_) * zoom_); }

    std::optional<std::pair<int, int>> cellAt(double mx, double my, int n) const
    {
        const double lx = viewX_ + (mx - view_.x) / zoom_ - layerOffX(n);
        const double ly = viewY_ + (my - view_.y) / zoom_ - layerOffY(n);
        const int c = static_cast<int>(std::floor(lx / smf2::kTileSize)), r = static_cast<int>(std::floor(ly / smf2::kTileSize));
        if (c < 0 || r < 0 || c >= level_.layerWidth(n) || r >= level_.layerHeight(n)) return std::nullopt;
        return std::make_pair(c, r);
    }

    void fit()
    {
        const double w = std::max(1, level_.width) * smf2::kTileSize, h = std::max(1, level_.height) * smf2::kTileSize;
        zoom_ = std::clamp(std::min(view_.w / w, view_.h / h) * 0.95, 0.1, 8.0);
        viewX_ = w / 2 - view_.w / 2 / zoom_;
        viewY_ = h / 2 - view_.h / 2 / zoom_;
    }

    void zoomAt(double mx, double my, double factor)
    {
        const double lx = viewX_ + (mx - view_.x) / zoom_, ly = viewY_ + (my - view_.y) / zoom_;
        zoom_ = std::clamp(zoom_ * factor, 0.1, 8.0);
        viewX_ = lx - (mx - view_.x) / zoom_;
        viewY_ = ly - (my - view_.y) / zoom_;
    }

    // --- Editing -----------------------------------------------------------------
    // The first change of a stroke takes the undo snapshot.
    void setCell(int c, int r, int value)
    {
        if (level_.at(layer_, c, r) == value) return;
        if (!strokeSnapped_) {
            snapshot();
            strokeSnapped_ = true;
        }
        level_.set(layer_, c, r, value);
    }

    void line(int c0, int r0, int c1, int r1, int value)
    {
        const int dc = std::abs(c1 - c0), dr = -std::abs(r1 - r0);
        const int sc = c0 < c1 ? 1 : -1, sr = r0 < r1 ? 1 : -1;
        int err = dc + dr;
        while (true) {
            setCell(c0, r0, value);
            if (c0 == c1 && r0 == r1) break;
            const int e2 = 2 * err;
            if (e2 >= dr) {
                err += dr;
                c0 += sc;
            }
            if (e2 <= dc) {
                err += dc;
                r0 += sr;
            }
        }
    }

    void fill(int c, int r, int value)
    {
        const int target = level_.at(layer_, c, r);
        if (target == value) return;
        const int w = level_.layerWidth(layer_), h = level_.layerHeight(layer_);
        std::vector<char> seen(static_cast<size_t>(w) * h, 0);
        std::vector<std::pair<int, int>> stack{{c, r}};
        int count = 0;
        while (!stack.empty()) {
            const auto [x, y] = stack.back();
            stack.pop_back();
            if (x < 0 || y < 0 || x >= w || y >= h) continue;
            char& s = seen[static_cast<size_t>(y) * w + x];
            if (s || level_.at(layer_, x, y) != target) continue;
            s = 1;
            setCell(x, y, value);
            ++count;
            stack.emplace_back(x + 1, y);
            stack.emplace_back(x - 1, y);
            stack.emplace_back(x, y + 1);
            stack.emplace_back(x, y - 1);
        }
        flash(std::format("Filled {} cells", count));
    }

    void pick(int c, int r)
    {
        const int g = std::max(0, level_.at(layer_, c, r));
        select(g);
        flash(std::format("Picked {}", describe(g)));
    }

    void select(int g)
    {
        selected_ = g;
        tab_ = smf2::isObjectGraphic(g) ? 1 : (tab_ == 1 ? 0 : tab_);
        if (tool_ == Tool::Pick || tool_ == Tool::Entrance || tool_ == Tool::Select) tool_ = Tool::Pencil;
    }

    static std::string describe(int g)
    {
        if (g == 0) return "empty";
        return std::format("{} {} ({})", smf2::isObjectGraphic(g) ? "object" : "tile", g, tileKind(g));
    }

    // --- Keys ----------------------------------------------------------------------
    void handleKeys()
    {
        for (const KeyPress& k : g_ui.keys) {
            const bool ctrl = (k.mods & GLFW_MOD_CONTROL) != 0, shift = (k.mods & GLFW_MOD_SHIFT) != 0;
            if (!focus_.empty()) { // a text field has the keyboard
                if (k.key == GLFW_KEY_BACKSPACE && !editBuf_.empty()) editBuf_.pop_back();
                if (k.key == GLFW_KEY_ENTER || k.key == GLFW_KEY_KP_ENTER) commitPending_ = true;
                if (k.key == GLFW_KEY_ESCAPE) focus_.clear();
                continue;
            }
            if (floating_) continue; // a region is being dragged: it is dropped first
            if (ctrl) {
                switch (k.key) {
                case GLFW_KEY_Z: shift ? redo() : undo(); break;
                case GLFW_KEY_Y: redo(); break;
                case GLFW_KEY_S: save(shift); break;
                case GLFW_KEY_O:
                    if (confirmDiscard())
                        if (const auto f = fileDialog(window_, false, file_)) open(*f);
                    break;
                case GLFW_KEY_N:
                    if (confirmDiscard()) newLevel();
                    break;
                case GLFW_KEY_C: copySelection(false); break;
                case GLFW_KEY_X: copySelection(true); break;
                case GLFW_KEY_V: paste(); break;
                case GLFW_KEY_A: selectAll(); break;
                default: break;
                }
                continue;
            }
            switch (k.key) {
            case GLFW_KEY_B: tool_ = Tool::Pencil; break;
            case GLFW_KEY_R: tool_ = Tool::Rect; break;
            case GLFW_KEY_F: tool_ = Tool::Fill; break;
            case GLFW_KEY_I: tool_ = Tool::Pick; break;
            case GLFW_KEY_M: tool_ = Tool::Select; break;
            case GLFW_KEY_DELETE: deleteSelection(); break;
            case GLFW_KEY_E: tool_ = Tool::Entrance; break;
            case GLFW_KEY_L: switchLayer(); break;
            case GLFW_KEY_H: showOther_ = !showOther_; break;
            case GLFW_KEY_G: grid_ = !grid_; break;
            case GLFW_KEY_T: trails_ = !trails_; break;
            case GLFW_KEY_V: trailLines_ = !trailLines_; break;
            case GLFW_KEY_LEFT:
            case GLFW_KEY_RIGHT: moveWindow((k.key == GLFW_KEY_LEFT ? -1 : 1) * (shift ? 5.0 : 1.0)); break;
            case GLFW_KEY_HOME: fit(); break;
            case GLFW_KEY_F5: play(shift); break;
            case GLFW_KEY_ESCAPE:
                rectDrag_ = false;
                if (holdMenu_) holdMenu_ = false;
                else if (!floating_) sel_.reset();
                break;
            case GLFW_KEY_LEFT_BRACKET:
            case GLFW_KEY_RIGHT_BRACKET: {
                const auto it = std::ranges::find(order_, selected_);
                const long i = it == order_.end() ? 0 : static_cast<long>(it - order_.begin());
                const long n = static_cast<long>(order_.size());
                select(order_[static_cast<size_t>(((i + (k.key == GLFW_KEY_RIGHT_BRACKET ? 1 : -1)) % n + n) % n)]);
                break;
            }
            default: break;
            }
        }
        if (!focus_.empty()) editBuf_ += g_ui.typed;
    }

    void switchLayer()
    {
        if (level_.width2 <= 0 || level_.height2 <= 0) return flash("This level has no layer 2 (set its size on the Level tab)");
        layer_ = layer_ == 1 ? 2 : 1;
        flash(std::format("Editing layer {}", layer_));
    }

    // --- Widgets ----------------------------------------------------------------
    void text(float x, float y, std::string_view s, Rgba c = kText) { font_.draw(r_, x, y, s, c); }

    void outline(float x, float y, float w, float h, Rgba c, float t = 1)
    {
        r_.fillRect(x, y, w, t, c);
        r_.fillRect(x, y + h - t, w, t, c);
        r_.fillRect(x, y, t, h, c);
        r_.fillRect(x + w - t, y, t, h, c);
    }

    bool button(float x, float y, float w, float h, std::string_view label, bool active = false,
                std::string_view tip = {})
    {
        const Rect b{x, y, w, h};
        const bool hover = b.contains(g_ui.mx, g_ui.my) && (inMenu_ || !underMenu());
        r_.fillRect(x, y, w, h, active ? kActive : hover ? kHover : kButton);
        text(x + (w - font_.width(label)) / 2, y + (h - font_.lineHeight()) / 2, label);
        if (hover && !tip.empty()) hoverText_ = tip;
        return hover && g_ui.pressed[0];
    }

    // A one-line text box; returns the new text when it is committed (Enter or
    // clicking elsewhere) and differs.
    std::optional<std::string> textField(std::string_view id, float x, float y, float w, std::string_view value)
    {
        const Rect b{x, y, w, 26};
        const bool focused = focus_ == id;
        const bool hover = b.contains(g_ui.mx, g_ui.my) && (inMenu_ || !underMenu());
        std::optional<std::string> result;
        if (focused && (commitPending_ || (g_ui.pressed[0] && !hover))) {
            if (editBuf_ != value) result = editBuf_;
            focus_.clear();
            commitPending_ = false;
        } else if (!focused && hover && g_ui.pressed[0]) {
            focus_ = id;
            editBuf_ = value;
        }
        const bool f = focus_ == id;
        r_.fillRect(x, y, w, 26, f ? Rgba{0.10f, 0.11f, 0.13f, 1} : kButton);
        if (f) outline(x, y, w, 26, kActive);
        std::string shown{f ? std::string_view{editBuf_} : value};
        while (!shown.empty() && font_.width(shown) > w - 14) shown.erase(0, 1);
        text(x + 6, y + (26 - font_.lineHeight()) / 2.0f, shown);
        if (f && std::fmod(glfwGetTime(), 1.0) < 0.6)
            r_.fillRect(x + 7 + font_.width(shown), y + 5, 1, 16, kText);
        return result;
    }

    // What was typed into a number field, without the spaces around it.
    static std::string_view trimmed(std::string_view s)
    {
        constexpr std::string_view kSpace = " \t";
        s.remove_prefix(std::min(s.find_first_not_of(kSpace), s.size()));
        s.remove_suffix(s.size() - std::min(s.find_last_not_of(kSpace) + 1, s.size()));
        return s;
    }

    std::optional<int> intField(std::string_view id, float x, float y, float w, int value)
    {
        const auto t = textField(id, x, y, w, std::format("{}", value));
        if (!t) return std::nullopt;
        if (const auto v = smf2::parseNumber<int>(trimmed(*t))) return v;
        flash(std::format("Not a number: {}", *t));
        return std::nullopt;
    }

    // A number that need not be whole (shown without trailing zeros).
    std::optional<double> numberField(std::string_view id, float x, float y, float w, double value)
    {
        const auto t = textField(id, x, y, w, std::format("{:g}", value));
        if (!t) return std::nullopt;
        if (const auto v = smf2::parseNumber<double>(trimmed(*t)); v && std::isfinite(*v)) return v;
        flash(std::format("Not a number: {}", *t));
        return std::nullopt;
    }

    // --- Level view -----------------------------------------------------------------
    // A map cell as it looks when the level starts, scale z at (x, y).
    // - A block that releases something (? blocks, bricks, switch blocks)
    //   shows it over the block, as the original editor's palette did.
    // - A switch block (62-65, or its outline 254-257) shows the dotted
    //   outline, with the solid block it turns into once the switch-palace
    //   block is pressed as a badge in the lower right corner (once the cell
    //   is big enough to see it).
    // - An object that acts by column shows the variant it has in `column`:
    //   its picture, and a mark where the variants look alike. column < 0
    //   (the palette): the picture of column 0, no mark.
    bool drawCell(int g, float x, float y, float z, float alpha = 1, int column = -1)
    {
        // The palette (column < 0) leaves out the path circle of turning objects.
        if (!r_.drawGraphic(shownAtStart(g), x, y, z, tick_, alpha, std::max(0, column), column >= 0)) return false;
        const float cell = smf2::kTileSize * z;
        const int pressed = shownWhenPressed(g);
        if (const int box = smf2::blockContents(pressed)) {
            constexpr float kItem = 0.8f; // of a tile
            const float off = cell * (1 - kItem) / 2;
            r_.drawSprite("Box_object", box + 1, x + off, y + off, smf2::kTileSize, smf2::kTileSize, z * kItem, alpha);
        }
        if (isSwitchBlock(pressed) && cell >= 16) {
            constexpr float kBadge = 0.45f; // of a tile
            const float off = cell * (1 - kBadge);
            r_.drawGraphic(pressed, x + off, y + off, z * kBadge, tick_, alpha);
        }
        if (const Variant* v = column >= 0 ? columnVariant(g, column) : nullptr; v && cell >= 16) {
            if (v->itemMark) {
                constexpr float kMark = 0.6f; // of a tile
                r_.drawSprite("Box_object", v->itemMark + 1, x + cell * (1 - kMark), y, smf2::kTileSize, smf2::kTileSize,
                              z * kMark, alpha);
            } else if (!v->mark.empty()) {
                const float h = static_cast<float>(font_.lineHeight());
                r_.fillRect(x, y, font_.width(v->mark) + 4, h, {0, 0, 0, 0.6f * alpha});
                text(x + 2, y, v->mark, {1, 1, 0.6f, alpha});
            }
        }
        return true;
    }

    void drawLayer(int n, float alpha)
    {
        const int w = level_.layerWidth(n), h = level_.layerHeight(n);
        const double ox = layerOffX(n), oy = layerOffY(n);
        // Visible cells, plus a margin for objects bigger than their cell (the
        // ring of Boo buddies reaches 5 1/2 cells out).
        constexpr int kMargin = 6;
        const int c0 = std::max(0, static_cast<int>(std::floor((viewX_ - ox) / smf2::kTileSize)) - kMargin);
        const int r0 = std::max(0, static_cast<int>(std::floor((viewY_ - oy) / smf2::kTileSize)) - kMargin);
        const int c1 = std::min(w - 1, static_cast<int>((viewX_ - ox + view_.w / zoom_) / smf2::kTileSize) + kMargin);
        const int r1 = std::min(h - 1, static_cast<int>((viewY_ - oy + view_.h / zoom_) / smf2::kTileSize) + kMargin);
        const float z = static_cast<float>(zoom_);
        for (int r = r0; r <= r1; ++r)
            for (int c = c0; c <= c1; ++c) {
                const int g = level_.at(n, c, r);
                if (g <= 0) continue;
                if (!drawCell(g, sx(ox + c * smf2::kTileSize), sy(oy + r * smf2::kTileSize), z, alpha, c)) {
                    // No picture: a labelled box, so it can still be seen and erased.
                    r_.fillRect(sx(ox + c * smf2::kTileSize), sy(oy + r * smf2::kTileSize), smf2::kTileSize * z, smf2::kTileSize * z, {0.8f, 0.2f, 0.6f, 0.5f * alpha});
                }
            }
    }

    void drawLevelView()
    {
        if (fitPending_) {
            fit();
            fitPending_ = false;
        }
        const bool over = view_.contains(g_ui.mx, g_ui.my) && focus_.empty() && !underMenu();
        hoverCell_ = over ? cellAt(g_ui.mx, g_ui.my, layer_) : std::nullopt;
        handleViewInput(over);

        r_.setClip(static_cast<int>(view_.x), static_cast<int>(view_.y), static_cast<int>(view_.w), static_cast<int>(view_.h));
        r_.fillRect(view_.x, view_.y, view_.w, view_.h, {0.07f, 0.08f, 0.09f, 1});
        const float z = static_cast<float>(zoom_);
        const float lw = level_.width * smf2::kTileSize * z, lh = level_.height * smf2::kTileSize * z;
        r_.fillRect(sx(0), sy(0), lw, lh, kSky);

        // Back to front by layer depth (header [7] layer 1, [12] layer 2).
        const double d1 = level_.header.size() > 7 ? level_.header[7] : 3;
        const double d2 = level_.header.size() > 12 ? level_.header[12] : 2;
        std::array order{2, 1};
        if (d2 > d1) std::ranges::reverse(order);
        for (const int n : order) {
            if (n == 2 && (level_.width2 <= 0 || level_.height2 <= 0)) continue;
            if (n != layer_ && !showOther_) continue;
            drawLayer(n, n == layer_ ? 1.0f : 0.4f);
        }

        if (grid_ && zoom_ >= 0.5) {
            const int n = layer_;
            const double ox = layerOffX(n), oy = layerOffY(n);
            const Rgba gc{0, 0, 0, 0.13f};
            const int w = level_.layerWidth(n), h = level_.layerHeight(n);
            const int c0 = std::max(0, static_cast<int>((viewX_ - ox) / smf2::kTileSize));
            const int c1 = std::min(w, static_cast<int>((viewX_ - ox + view_.w / zoom_) / smf2::kTileSize) + 1);
            const int r0 = std::max(0, static_cast<int>((viewY_ - oy) / smf2::kTileSize));
            const int r1 = std::min(h, static_cast<int>((viewY_ - oy + view_.h / zoom_) / smf2::kTileSize) + 1);
            for (int c = c0; c <= c1; ++c) r_.fillRect(sx(ox + c * smf2::kTileSize), sy(oy), 1, h * smf2::kTileSize * z, gc);
            for (int r = r0; r <= r1; ++r) r_.fillRect(sx(ox), sy(oy + r * smf2::kTileSize), w * smf2::kTileSize * z, 1, gc);
        }
        outline(sx(0) - 1, sy(0) - 1, lw + 2, lh + 2, {1, 1, 1, 0.5f});
        drawTrails();

        // Exits (on layer 1) and entrances.
        static constexpr std::array<std::string_view, 7> kExitNames{"?", "door", "door", "pipe v", "pipe ^", "pipe <", "pipe >"};
        for (size_t i = 0; i < level_.exits.size(); ++i) {
            const auto& e = level_.exits[i];
            if (!std::isfinite(e[0]) || !std::isfinite(e[1])) continue;
            const float x = sx(e[0] * smf2::kTileSize), y = sy(e[1] * smf2::kTileSize);
            if (tool_ == Tool::Entrance && exitSelected_ && i == exSel_)
                outline(x - 4, y - 4, smf2::kTileSize * z + 8, smf2::kTileSize * z + 8, kSelect, 2);
            r_.fillRect(x, y, smf2::kTileSize * z, smf2::kTileSize * z, {1, 0.55f, 0.1f, 0.45f});
            outline(x, y, smf2::kTileSize * z, smf2::kTileSize * z, {1, 0.55f, 0.1f, 1}, 2);
            const int kind = std::isfinite(e[2]) ? std::clamp(static_cast<int>(e[2]), 0, 6) : 0;
            const int target = std::isfinite(e[3]) ? static_cast<int>(e[3]) : 0;
            label(x, y - font_.lineHeight() - 2, std::format("exit: {} to {}", kExitNames[static_cast<size_t>(kind)], target));
        }
        const bool entTool = tool_ == Tool::Entrance;
        for (size_t i = 0; i < level_.entrances.size(); ++i) {
            const auto& e = level_.entrances[i];
            if (!std::isfinite(e[1]) || !std::isfinite(e[2])) continue;
            const float x = sx(e[1]), y = sy(e[2] + smf2::kTileSize); // small Mario: the lower 20 px of the 40 px entry box
            r_.drawSprite("Mario_1", 2, x, y, 14, 20, z, i == 0 ? 1.0f : 0.6f);
            const bool sel = entTool && !exitSelected_ && i == entSel_;
            if (sel) outline(x - 4, y - 4, 14 * z + 8, 20 * z + 8, kSelect, 2);
            outline(x - 1, y - 1, 14 * z + 2, 20 * z + 2, i == 0 ? Rgba{0.2f, 1, 0.3f, 1} : Rgba{0.4f, 0.8f, 1, 1}, 2);
            std::string name = i == 0 ? std::string{"start"} : std::format("entrance {}", i);
            const Arrival* a = arrival(e[0]);
            if (!a) name += std::format(", action {}", static_cast<int>(e[0]));
            else if (!a->mark.empty()) name += std::format(", {}", a->mark);
            name += facesLeft(e) ? " <" : " >";
            if (i == testEntrance_ && i != 0) name += "  (Play starts here)";
            label(x, y - font_.lineHeight() - 2, name);
        }

        drawSelection();

        // What the tool will do.
        if (rectDrag_ && hoverCell_) {
            const int c0 = std::min(rectC_, hoverCell_->first), c1 = std::max(rectC_, hoverCell_->first);
            const int r0 = std::min(rectR_, hoverCell_->second), r1 = std::max(rectR_, hoverCell_->second);
            const double ox = layerOffX(layer_), oy = layerOffY(layer_);
            if (rectValue_ > 0)
                for (int r = r0; r <= r1; ++r)
                    for (int c = c0; c <= c1; ++c) drawCell(rectValue_, sx(ox + c * smf2::kTileSize), sy(oy + r * smf2::kTileSize), z, 0.6f, c);
            const float x = sx(ox + c0 * smf2::kTileSize), y = sy(oy + r0 * smf2::kTileSize);
            const float w = (c1 - c0 + 1) * smf2::kTileSize * z, h = (r1 - r0 + 1) * smf2::kTileSize * z;
            r_.fillRect(x, y, w, h, rectValue_ > 0 ? Rgba{1, 1, 1, 0.12f} : Rgba{1, 0.2f, 0.2f, 0.25f});
            outline(x, y, w, h, kSelect, 2);
            label(x, y + h + 2, std::format("{} x {}", c1 - c0 + 1, r1 - r0 + 1));
        } else if (hoverCell_ && !panning_) {
            const double ox = layerOffX(layer_), oy = layerOffY(layer_);
            const float x = sx(ox + hoverCell_->first * smf2::kTileSize), y = sy(oy + hoverCell_->second * smf2::kTileSize);
            if ((tool_ == Tool::Pencil || tool_ == Tool::Rect) && selected_ > 0 && !g_ui.down[1])
                drawCell(selected_, x, y, z, 0.55f, hoverCell_->first);
            if (tool_ != Tool::Entrance) outline(x, y, smf2::kTileSize * z, smf2::kTileSize * z, kSelect, 2);
        }
        if (tool_ == Tool::Entrance && hoverCell_ && !panning_ && !entDrag_) {
            // Where a click puts the selected entrance (Shift: a new one).
            const double lx = viewX_ + (g_ui.mx - view_.x) / zoom_, ly = viewY_ + (g_ui.my - view_.y) / zoom_;
            const auto pos = entrancePosAt(g_ui.mx, g_ui.my);
            if (pos && entranceAt(lx, ly) < 0) {
                const float x = sx(pos->x), y = sy(pos->y + smf2::kTileSize); // small Mario: the lower half of the box
                r_.drawSprite("Mario_1", 2, x, y, kMarioW, smf2::kTileSize, z, 0.5f);
                outline(x - 1, y - 1, kMarioW * z + 2, smf2::kTileSize * z + 2, kSelect, 2);
            }
        }
        r_.setClip(0, 0, 0, 0);
    }

    void label(float x, float y, std::string_view s)
    {
        r_.fillRect(x - 2, y, font_.width(s) + 6, static_cast<float>(font_.lineHeight()), {0, 0, 0, 0.6f});
        text(x + 1, y, s);
    }

    void handleViewInput(bool over)
    {
        // Pan: middle drag, or Space + left drag.
        const bool space = glfwGetKey(window_, GLFW_KEY_SPACE) == GLFW_PRESS && focus_.empty();
        if (over && (g_ui.pressed[2] || (space && g_ui.pressed[0]))) {
            panning_ = true;
            panButton_ = g_ui.pressed[2] ? 2 : 0;
            panMx_ = g_ui.mx;
            panMy_ = g_ui.my;
            panVX_ = viewX_;
            panVY_ = viewY_;
        }
        if (panning_) {
            viewX_ = panVX_ - (g_ui.mx - panMx_) / zoom_;
            viewY_ = panVY_ - (g_ui.my - panMy_) / zoom_;
            if (!g_ui.down[panButton_]) panning_ = false;
            return;
        }
        if (over && g_ui.scroll != 0) zoomAt(g_ui.mx, g_ui.my, std::pow(1.2, g_ui.scroll));

        // Strokes: left draws, right erases.
        const bool alt = glfwGetKey(window_, GLFW_KEY_LEFT_ALT) == GLFW_PRESS ||
                         glfwGetKey(window_, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS;
        if (tool_ == Tool::Entrance && !alt) {
            entranceInput(over);
            return;
        }
        if (tool_ == Tool::Select && !alt) {
            selectInput(over);
            return;
        }
        for (const int b : {0, 1}) {
            if (!(over && g_ui.pressed[b] && hoverCell_)) continue;
            const auto [c, r] = *hoverCell_;
            const int value = b == 0 ? selected_ : 0;
            strokeSnapped_ = false;
            if (b == 0 && alt) {
                pick(c, r);
                continue;
            }
            const Tool t = b == 1 && (tool_ == Tool::Pick || tool_ == Tool::Entrance) ? Tool::Pencil : tool_;
            switch (t) {
            case Tool::Pencil:
                stroking_ = true;
                strokeButton_ = b;
                strokeValue_ = value;
                lastC_ = c;
                lastR_ = r;
                setCell(c, r, value);
                break;
            case Tool::Rect:
                rectDrag_ = true;
                rectButton_ = b;
                rectValue_ = value;
                rectC_ = c;
                rectR_ = r;
                break;
            case Tool::Fill: fill(c, r, value); break;
            case Tool::Pick: pick(c, r); break;
            case Tool::Entrance: // handled by entranceInput()
            case Tool::Select: break; // and selectInput()
            }
        }
        if (stroking_) {
            if (hoverCell_ && (hoverCell_->first != lastC_ || hoverCell_->second != lastR_)) {
                line(lastC_, lastR_, hoverCell_->first, hoverCell_->second, strokeValue_);
                lastC_ = hoverCell_->first;
                lastR_ = hoverCell_->second;
            }
            if (!g_ui.down[strokeButton_]) stroking_ = false;
        }
        if (rectDrag_ && !g_ui.down[rectButton_]) {
            rectDrag_ = false;
            if (hoverCell_) {
                strokeSnapped_ = false;
                const int c0 = std::min(rectC_, hoverCell_->first), c1 = std::max(rectC_, hoverCell_->first);
                const int r0 = std::min(rectR_, hoverCell_->second), r1 = std::max(rectR_, hoverCell_->second);
                for (int r = r0; r <= r1; ++r)
                    for (int c = c0; c <= c1; ++c) setCell(c, r, rectValue_);
            }
        }
    }

    // --- Selection (the Select tool) ---------------------------------------------------
    // A region of one layer's cells (tiles and objects alike) can be marked,
    // dragged somewhere else (or a copy of it, with Ctrl), copied, cut, pasted
    // and cleared. Exits on its cells (layer 1) go with them; entrances stay.
    // Empty cells in what is moved or pasted leave what is under them.

    // The cell under screen (mx, my) in layer n, also outside the layer.
    std::pair<int, int> rawCellAt(double mx, double my, int n) const
    {
        const double lx = viewX_ + (mx - view_.x) / zoom_ - layerOffX(n);
        const double ly = viewY_ + (my - view_.y) / zoom_ - layerOffY(n);
        return {static_cast<int>(std::floor(lx / smf2::kTileSize)), static_cast<int>(std::floor(ly / smf2::kTileSize))};
    }

    // The part of g inside its layer; nullopt if none is.
    std::optional<Region> clipped(Region g) const
    {
        const int c1 = std::min(g.c0 + g.cols, level_.layerWidth(g.layer)), r1 = std::min(g.r0 + g.rows, level_.layerHeight(g.layer));
        g.c0 = std::max(0, g.c0);
        g.r0 = std::max(0, g.r0);
        g.cols = c1 - g.c0;
        g.rows = r1 - g.r0;
        if (g.cols <= 0 || g.rows <= 0) return std::nullopt;
        return g;
    }

    static bool exitIn(const std::array<double, 4>& e, const Region& g)
    {
        return std::isfinite(e[0]) && std::isfinite(e[1]) && g.contains(static_cast<int>(e[0]), static_cast<int>(e[1]));
    }

    Clip copyRegion(const Region& g) const
    {
        Clip k{g.cols, g.rows, std::vector<int>(static_cast<size_t>(g.cols) * g.rows, 0), {}};
        for (int r = 0; r < g.rows; ++r)
            for (int c = 0; c < g.cols; ++c)
                k.cells[static_cast<size_t>(r) * g.cols + c] = std::max(0, level_.at(g.layer, g.c0 + c, g.r0 + r));
        if (g.layer == 1)
            for (const auto& e : level_.exits)
                if (exitIn(e, g)) k.exits.push_back({e[0] - g.c0, e[1] - g.r0, e[2], e[3]});
        return k;
    }

    // Empties g's cells (and removes the exits on them). No undo step.
    void clearRegion(const Region& g)
    {
        for (int r = 0; r < g.rows; ++r)
            for (int c = 0; c < g.cols; ++c) level_.set(g.layer, g.c0 + c, g.r0 + r, 0);
        if (g.layer == 1) std::erase_if(level_.exits, [&](const auto& e) { return exitIn(e, g); });
        if (exSel_ >= level_.exits.size()) {
            exSel_ = 0;
            exitSelected_ = false;
        }
    }

    // Puts k's cells with its top-left at (c0, r0) of layer n: what falls
    // outside the layer is dropped, empty cells leave what is there. No undo step.
    void stamp(const Clip& k, int n, int c0, int r0)
    {
        const Region bounds{n, 0, 0, level_.layerWidth(n), level_.layerHeight(n)};
        for (int r = 0; r < k.rows; ++r)
            for (int c = 0; c < k.cols; ++c)
                if (const int v = k.cells[static_cast<size_t>(r) * k.cols + c]; v > 0 && bounds.contains(c0 + c, r0 + r))
                    level_.set(n, c0 + c, r0 + r, v);
        if (n != 1) return;
        for (const auto& e : k.exits) {
            const std::array<double, 4> moved{e[0] + c0, e[1] + r0, e[2], e[3]};
            if (!exitIn(moved, bounds)) continue;
            std::erase_if(level_.exits, [&](const auto& x) { return x[0] == moved[0] && x[1] == moved[1]; }); // one per cell
            level_.exits.push_back(moved);
        }
    }

    void selectInput(bool over)
    {
        if (sel_ && sel_->layer != layer_ && !floating_) sel_.reset(); // the layer was switched
        const auto raw = rawCellAt(g_ui.mx, g_ui.my, layer_);
        if (over && g_ui.pressed[1] && !floating_) sel_.reset();
        if (over && g_ui.pressed[0] && hoverCell_ && !floating_) {
            if (sel_ && sel_->contains(raw.first, raw.second)) {
                movePending_ = true; // a drag moves it, once the mouse is on another cell
                moveCopy_ = ctrlHeld();
                pressCell_ = raw;
                grab_ = {raw.first - sel_->c0, raw.second - sel_->r0};
            } else {
                marking_ = true;
                pressCell_ = *hoverCell_;
                sel_ = Region{layer_, hoverCell_->first, hoverCell_->second, 1, 1};
            }
        }
        if (marking_) {
            // From the pressed cell to the one under the mouse, kept in the layer.
            const int c = std::clamp(raw.first, 0, level_.layerWidth(layer_) - 1);
            const int r = std::clamp(raw.second, 0, level_.layerHeight(layer_) - 1);
            sel_ = Region{layer_, std::min(c, pressCell_.first), std::min(r, pressCell_.second),
                          std::abs(c - pressCell_.first) + 1, std::abs(r - pressCell_.second) + 1};
            if (!g_ui.down[0]) marking_ = false;
        }
        if (movePending_ && g_ui.down[0] && raw != pressCell_ && sel_) {
            movePending_ = false;
            snapshot();
            floating_ = copyRegion(*sel_);
            if (!moveCopy_) clearRegion(*sel_);
        }
        if (!g_ui.down[0]) movePending_ = false;
        if (floating_ && sel_) {
            sel_->c0 = raw.first - grab_.first;
            sel_->r0 = raw.second - grab_.second;
            if (!g_ui.down[0]) { // dropped
                stamp(*floating_, sel_->layer, sel_->c0, sel_->r0);
                floating_.reset();
                sel_ = clipped(*sel_);
                flash(moveCopy_ ? "Copied here" : "Moved here");
            }
        }
    }

    // The region, and what is being moved, over the level.
    void drawSelection()
    {
        if (!sel_ || sel_->layer != layer_ || (tool_ != Tool::Select && !floating_)) return;
        const float z = static_cast<float>(zoom_);
        const double ox = layerOffX(layer_), oy = layerOffY(layer_);
        const Region& g = *sel_;
        if (floating_)
            for (int r = 0; r < floating_->rows; ++r)
                for (int c = 0; c < floating_->cols; ++c)
                    if (const int v = floating_->cells[static_cast<size_t>(r) * floating_->cols + c]; v > 0)
                        drawCell(v, sx(ox + (g.c0 + c) * smf2::kTileSize), sy(oy + (g.r0 + r) * smf2::kTileSize), z, 0.85f,
                                 g.c0 + c);
        const float x = sx(ox + g.c0 * smf2::kTileSize), y = sy(oy + g.r0 * smf2::kTileSize);
        const float w = static_cast<float>(g.cols) * smf2::kTileSize * z, h = static_cast<float>(g.rows) * smf2::kTileSize * z;
        r_.fillRect(x, y, w, h, withAlpha(kSelect, floating_ ? 0.06f : 0.12f));
        outline(x - 1, y - 1, w + 2, h + 2, kBack, 1); // so it shows on the sky too
        outline(x, y, w, h, kSelect, 2);
        label(x, y + h + 2, std::format("{} x {}", g.cols, g.rows));
    }

    void copySelection(bool cut)
    {
        if (!sel_ || sel_->layer != layer_ || floating_) return flash("Select a region first (Select tool, M)");
        clipboard_ = copyRegion(*sel_);
        if (cut) {
            snapshot();
            clearRegion(*sel_);
        }
        flash(std::format("{} {} x {} cells", cut ? "Cut" : "Copied", sel_->cols, sel_->rows));
    }

    // The clipboard at the cell under the mouse (else the view's top-left),
    // selected so it can be dragged on.
    void paste()
    {
        if (clipboard_.cells.empty()) return flash("Nothing copied yet (Ctrl+C)");
        if (floating_) return;
        const auto at = hoverCell_ ? *hoverCell_ : rawCellAt(view_.x, view_.y, layer_);
        const int c0 = std::clamp(at.first, 0, std::max(0, level_.layerWidth(layer_) - 1));
        const int r0 = std::clamp(at.second, 0, std::max(0, level_.layerHeight(layer_) - 1));
        snapshot();
        stamp(clipboard_, layer_, c0, r0);
        sel_ = clipped(Region{layer_, c0, r0, clipboard_.cols, clipboard_.rows});
        tool_ = Tool::Select;
        flash(std::format("Pasted {} x {} cells: drag them on", clipboard_.cols, clipboard_.rows));
    }

    void deleteSelection()
    {
        if (!sel_ || sel_->layer != layer_ || floating_) return;
        snapshot();
        clearRegion(*sel_);
        flash(std::format("Cleared {} x {} cells", sel_->cols, sel_->rows));
    }

    void selectAll()
    {
        if (floating_) return;
        sel_ = clipped(Region{layer_, 0, 0, level_.layerWidth(layer_), level_.layerHeight(layer_)});
        tool_ = Tool::Select;
    }

    // --- Entrances -------------------------------------------------------------------
    // Entrances are in layer 1's pixels: [action, x, y, facing], (x, y) the
    // top-left of Mario's 14 x 40 box as he arrives (Mario_10).
    static constexpr int kMarioW = 14;
    static constexpr int kEntryH = 2 * smf2::kTileSize;
    // Snapped x positions: every half tile, 3 px in, so Mario stands at a
    // tile's left edge (x = 20c + 3, as most of the game's levels have it) or
    // in the middle of a two-tile pipe (20c + 13: levels 2, 3, 20, 22, ...).
    static constexpr int kSnapX = smf2::kTileSize / 2;
    static constexpr int kSnapInset = 3;
    // Facing is Mario's own lr: 1 right, 2 left. The pipe animation picks its
    // frame as base + lr, so any other value shows the wrong frame (or none).
    // Earlier versions of this editor wrote -1 for left; open() converts it.
    static constexpr double kFaceRight = 1;
    static constexpr double kFaceLeft = 2;
    static bool facesLeft(const std::array<double, 4>& e) { return e[3] == kFaceLeft; }

    struct EntrancePos {
        double x, y;
        bool operator==(const EntrancePos&) const = default;
    };

    bool ctrlHeld() const
    {
        return glfwGetKey(window_, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ||
               glfwGetKey(window_, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS;
    }

    // Where an entrance goes for the mouse at screen (mx, my): Mario centred
    // on the cursor with his feet on the bottom of the cell under it, x on
    // the half-tile grid. With Ctrl, to the pixel: his feet at the cursor.
    // Nothing outside layer 1.
    std::optional<EntrancePos> entrancePosAt(double mx, double my) const
    {
        const auto cell = cellAt(mx, my, 1);
        if (!cell) return std::nullopt;
        const double lx = viewX_ + (mx - view_.x) / zoom_, ly = viewY_ + (my - view_.y) / zoom_;
        const double left = lx - kMarioW / 2.0;
        if (ctrlHeld()) return EntrancePos{std::round(left), std::round(ly) - kEntryH};
        return EntrancePos{std::round((left - kSnapInset) / kSnapX) * kSnapX + kSnapInset,
                           static_cast<double>((cell->second + 1) * smf2::kTileSize - kEntryH)};
    }

    // The entrance whose box is under level pixel (lx, ly), the last drawn
    // (topmost) first; -1 if none.
    int entranceAt(double lx, double ly) const
    {
        for (int i = static_cast<int>(level_.entrances.size()) - 1; i >= 0; --i) {
            const auto& e = level_.entrances[static_cast<size_t>(i)];
            if (std::isfinite(e[1]) && std::isfinite(e[2]) && lx >= e[1] - 3 && lx < e[1] + kMarioW + 3 && ly >= e[2] &&
                ly < e[2] + kEntryH)
                return i;
        }
        return -1;
    }

    void entranceInput(bool over)
    {
        const auto cell = over ? cellAt(g_ui.mx, g_ui.my, 1) : std::nullopt;
        const auto pos = over ? entrancePosAt(g_ui.mx, g_ui.my) : std::nullopt;
        const double lx = viewX_ + (g_ui.mx - view_.x) / zoom_, ly = viewY_ + (g_ui.my - view_.y) / zoom_;
        const bool shift = glfwGetKey(window_, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                           glfwGetKey(window_, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
        if (over && g_ui.pressed[0]) {
            const int hit = entranceAt(lx, ly);
            const int exitHit = cell ? exitAt(cell->first, cell->second) : -1;
            if (shift) {
                if (pos) addEntrance(*pos);
            } else if (hit >= 0 || exitHit >= 0) {
                exitSelected_ = hit < 0;
                (exitSelected_ ? exSel_ : entSel_) = static_cast<size_t>(exitSelected_ ? exitHit : hit);
                entDrag_ = true;
                entDragMoved_ = false;
            } else if (moveSelected(cell, pos, true)) {
                flash(std::format("{} moved here", exitSelected_ ? std::format("Exit {}", exSel_) : entranceName(entSel_)));
            }
        }
        if (entDrag_) {
            if (!g_ui.down[0]) entDrag_ = false;
            else if (moveSelected(cell, pos, !entDragMoved_)) entDragMoved_ = true; // one undo step per drag
        }
        if (over && g_ui.pressed[1]) {
            const int hit = entranceAt(lx, ly);
            const int exitHit = cell ? exitAt(cell->first, cell->second) : -1;
            if (hit >= 0) deleteEntrance(static_cast<size_t>(hit));
            else if (exitHit >= 0) deleteExit(static_cast<size_t>(exitHit));
        }
    }

    // Puts the selected exit in cell, or the selected entrance at pos; false
    // if there is no such place or it is there already.
    bool moveSelected(std::optional<std::pair<int, int>> cell, std::optional<EntrancePos> pos, bool undoable)
    {
        if (exitSelected_) {
            if (!cell || exSel_ >= level_.exits.size()) return false;
            auto& ex = level_.exits[exSel_];
            if (ex[0] == cell->first && ex[1] == cell->second) return false;
            if (undoable) snapshot();
            ex[0] = cell->first;
            ex[1] = cell->second;
            return true;
        }
        if (!pos || entSel_ >= level_.entrances.size()) return false;
        const auto& e = level_.entrances[entSel_];
        if (EntrancePos{e[1], e[2]} == *pos) return false;
        if (undoable) snapshot();
        placeEntrance(level_, entSel_, *pos);
        return true;
    }

    // Exits: [tile x, tile y, kind, target entrance] on layer 1.
    int exitAt(int col, int row) const
    {
        for (int i = static_cast<int>(level_.exits.size()) - 1; i >= 0; --i) {
            const auto& ex = level_.exits[static_cast<size_t>(i)];
            if (ex[0] == col && ex[1] == row) return i;
        }
        return -1;
    }

    void addExit(int col, int row)
    {
        snapshot();
        const double target = entSel_ < level_.entrances.size() ? static_cast<double>(entSel_) : 0.0;
        level_.exits.push_back({static_cast<double>(col), static_cast<double>(row), 1, target});
        exSel_ = level_.exits.size() - 1;
        exitSelected_ = true;
        tool_ = Tool::Entrance;
        flash(std::format("Added exit {}, a door to {}: drag it into place", exSel_, entranceName(static_cast<size_t>(target))));
    }

    void deleteExit(size_t i)
    {
        snapshot();
        level_.exits.erase(level_.exits.begin() + static_cast<std::ptrdiff_t>(i));
        if (exSel_ >= level_.exits.size()) exSel_ = level_.exits.empty() ? 0 : level_.exits.size() - 1;
        if (level_.exits.empty()) exitSelected_ = false;
        flash(std::format("Deleted exit {}", i));
    }

    // Mario enters 40 px tall (Mario_10, before he takes his form) and pos is
    // the top of that box. Snapped, his feet are at a cell's bottom: any lower
    // and he starts inside the floor and dies at once.
    static void placeEntrance(LevelCode& l, size_t i, EntrancePos pos)
    {
        if (l.entrances.size() <= i) l.entrances.resize(i + 1, {0, 0, 0, 1});
        l.entrances[i][1] = pos.x;
        l.entrances[i][2] = pos.y;
    }

    void addEntrance(EntrancePos pos)
    {
        snapshot();
        level_.entrances.push_back({0, 0, 0, 1});
        entSel_ = level_.entrances.size() - 1;
        exitSelected_ = false;
        placeEntrance(level_, entSel_, pos);
        tool_ = Tool::Entrance;
        flash(std::format("Added {} (exits can lead to it: Level tab)", entranceName(entSel_)));
    }

    // Exits lead to entrances by number: they follow the renumbering, and
    // the ones that led to a deleted entrance go to the start.
    void deleteEntrance(size_t i)
    {
        if (level_.entrances.size() <= 1) return flash("The level needs an entrance: Mario starts at it");
        snapshot();
        level_.entrances.erase(level_.entrances.begin() + static_cast<std::ptrdiff_t>(i));
        int redirected = 0;
        for (auto& x : level_.exits) {
            if (!std::isfinite(x[3])) continue;
            const auto t = static_cast<size_t>(std::max(0.0, x[3]));
            if (t == i) x[3] = 0, ++redirected;
            else if (t > i) x[3] = static_cast<double>(t - 1);
        }
        if (testEntrance_ == i) testEntrance_ = 0;
        else if (testEntrance_ > i) --testEntrance_;
        entSel_ = std::min(entSel_ > i ? entSel_ - 1 : entSel_, level_.entrances.size() - 1);
        flash(std::format("Deleted entrance {}{}", i,
                          redirected ? std::format(", {} exit(s) to it now lead to the start", redirected) : std::string{}));
    }

    // Entrance i becomes 0, where the level starts (the two swap numbers,
    // exits included, so every exit still leads to the same place).
    void makeStart(size_t i)
    {
        if (i == 0 || i >= level_.entrances.size()) return;
        snapshot();
        std::swap(level_.entrances[0], level_.entrances[i]);
        for (auto& x : level_.exits) {
            if (!std::isfinite(x[3])) continue;
            if (x[3] == 0) x[3] = static_cast<double>(i);
            else if (x[3] == static_cast<double>(i)) x[3] = 0;
        }
        auto swapIndex = [i](size_t& v) { v = v == 0 ? i : v == i ? 0 : v; };
        swapIndex(testEntrance_);
        swapIndex(entSel_);
        flash(std::format("Mario now starts at what was entrance {}", i));
    }

    static std::string entranceName(size_t i) { return i == 0 ? std::string{"the start"} : std::format("entrance {}", i); }

    // How Mario arrives, by entrance action: what the original levels use.
    // (1, 4, 5, 8 and 9 are going in: a door or a pipe that ends the level.)
    struct Arrival {
        int action;
        std::string_view name;
        std::string_view mark;
    };
    static constexpr std::array<Arrival, 5> kArrivals{{{0, "Standing", ""},
                                                       {2, "Pipe, rising", "pipe ^"},
                                                       {3, "Pipe, dropping", "pipe v"},
                                                       {6, "Pipe, to the right", "pipe >"},
                                                       {7, "Pipe, to the left", "pipe <"}}};
    static const Arrival* arrival(double action)
    {
        const auto a = std::ranges::find_if(kArrivals, [action](const Arrival& x) { return x.action == action; });
        return a == kArrivals.end() ? nullptr : &*a;
    }

    // --- Toolbar ----------------------------------------------------------------------
    void drawToolbar()
    {
        // As many rows as the buttons need in the level view's width (the
        // height of the last frame's: the view under it is laid out already).
        r_.fillRect(0, 0, view_.w, toolbarH_, kBar);
        constexpr float kLeft = 8, h = 30;
        float x = kLeft, y = 7;
        // Where a w wide button goes: on the next row if this one is full.
        auto place = [&](float w) {
            if (x > kLeft && x + w > view_.w - 8) {
                x = kLeft;
                y += h + 6;
            }
        };
        auto btn = [&](std::string_view label, bool active, std::string_view tip) {
            const float w = font_.width(label) + 22;
            place(w);
            const bool hit = button(x, y, w, h, label, active, tip);
            x += w + 4;
            return hit;
        };
        auto gap = [&] { x += 12; };
        if (btn("New", false, "New level (Ctrl+N)") && confirmDiscard()) newLevel();
        if (btn("Open", false, "Open a level file (Ctrl+O)") && confirmDiscard())
            if (const auto f = fileDialog(window_, false, file_)) open(*f);
        if (btn("Save", false, "Save (Ctrl+S)")) save(false);
        if (btn("Save as", false, "Save under another name (Ctrl+Shift+S)")) save(true);
        gap();
        struct ToolButton {
            Tool tool;
            std::string_view name, tip;
        };
        static constexpr std::array<ToolButton, 6> kTools{{
            {Tool::Pencil, "Pencil", "Draw cells (B). Right button erases."},
            {Tool::Rect, "Rectangle", "Fill a rectangle (R). Right button erases one."},
            {Tool::Fill, "Fill", "Fill connected cells of one graphic (F)"},
            {Tool::Pick, "Pick", "Take the graphic under the cursor (I, or Alt+click)"},
            {Tool::Entrance, "Entrances",
             "Entrances and exits (E): click one to select it and drag it, click elsewhere to move the selected one "
             "there, Shift+click to add an entrance, right-click one to delete it. Ctrl: place to the pixel"},
            {Tool::Select, "Select",
             "Select a region (M): drag to mark it, drag it to move it (Ctrl: a copy). Ctrl+C / X / V copy, cut, paste; "
             "Delete clears it; Ctrl+A all; right-click or Escape: none"},
        }};
        for (const ToolButton& t : kTools)
            if (btn(t.name, tool_ == t.tool, t.tip)) tool_ = t.tool;
        gap();
        if (btn(layer_ == 1 ? "Layer 1" : "Layer 2", false, "Switch the layer you edit (L)")) switchLayer();
        if (btn("Other layer", showOther_, "Show the other layer, faded (H)")) showOther_ = !showOther_;
        if (btn("Grid", grid_, "Grid lines (G)")) grid_ = !grid_;
        if (btn("Fit", false, "Fit the level in view (Home)")) fit();
        gap();
        if (btn("Undo", false, "Undo (Ctrl+Z)")) undo();
        if (btn("Redo", false, "Redo (Ctrl+Y)")) redo();
        gap();
        if (btn("Play", false, "Play in smf2_play (F5; with the trails shown, from where their window begins; Shift+F5 starts Mario at the cursor)")) play(false);
        // Keys held down while playing and in the trails: a menu under this.
        {
            const std::string label = std::format("Hold: {}", heldLabel(hold_));
            const float w = font_.width(label) + 50;
            place(w);
            if (button(x, y, w, h, label, holdMenu_, "Keys held down while playing (F5) and in the trails"))
                holdMenu_ = !holdMenu_;
            // The menu's arrow.
            const float ax = x + w - 16, ay = y + h / 2 - 1;
            r_.line(ax - 4, ay - 2, ax, ay + 2, 2, kText);
            r_.line(ax, ay + 2, ax + 4, ay - 2, 2, kText);
            holdButton_ = {x, y, w, h};
            x += w + 4;
        }
        if (btn(std::format("Suit: {}", kSuitNames[static_cast<size_t>(suit_ - 1)]), false, "Mario's suit at the start, for Play and the trails (click to change)"))
            suit_ = suit_ % 4 + 1;
        gap();
        if (btn("Trails", trails_, "Paths of Mario, the enemies and the platforms in a run of the level (T)")) trails_ = !trails_;
        toolbarH_ = y + h + 7;
    }

    // "Right+Up", or "nothing".
    static std::string heldLabel(const smf2::Input& keys)
    {
        std::string out;
        for (const auto& [key, field] : smf2::kHeldKeys) {
            if (!(keys.*field)) continue;
            if (!out.empty()) out += '+';
            out += static_cast<char>(std::toupper(static_cast<unsigned char>(key[0])));
            out += key.substr(1);
        }
        return out.empty() ? "nothing" : out;
    }

    // Whether the mouse is on the open Hold menu (what is under it takes no clicks).
    bool underMenu() const { return holdMenu_ && holdMenuRect_.contains(g_ui.mx, g_ui.my); }

    // The Hold menu, under its toolbar button: a check box per key (any
    // combination), and Nothing. Clicking elsewhere closes it.
    void drawHoldMenu()
    {
        if (!holdMenu_) return;
        constexpr float kRowH = 28, kW = 200;
        const float x = holdButton_.x, y0 = holdButton_.y + holdButton_.h + 2;
        const float h = (smf2::kHeldKeys.size() + 1) * kRowH + 10;
        holdMenuRect_ = {x, y0, kW, h};
        if (g_ui.pressed[0] && !holdMenuRect_.contains(g_ui.mx, g_ui.my) &&
            !holdButton_.contains(g_ui.mx, g_ui.my)) {
            holdMenu_ = false; // a click elsewhere (which that does too)
            return;
        }
        inMenu_ = true;
        r_.fillRect(x + 3, y0 + 3, kW, h, {0, 0, 0, 0.4f}); // shadow
        r_.fillRect(x, y0, kW, h, kBar);
        outline(x, y0, kW, h, kHover);
        float y = y0 + 5;
        for (const auto& [key, field] : smf2::kHeldKeys) {
            std::string label{key};
            label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
            if (key == "up") label += "  (jump)";
            else if (key == "carry") label += "  (X)";
            const bool on = hold_.*field;
            if (menuRow(x + 5, y, kW - 10, kRowH - 2, label, on)) hold_.*field = !on;
            y += kRowH;
        }
        r_.fillRect(x + 8, y + 1, kW - 16, 1, kHover);
        if (menuRow(x + 5, y + 3, kW - 10, kRowH - 2, "Nothing", !smf2::anyHeld(hold_))) hold_ = {};
        inMenu_ = false;
    }

    // A menu row with a check box; true when clicked.
    bool menuRow(float x, float y, float w, float h, std::string_view label, bool checked)
    {
        const bool hover = Rect{x, y, w, h}.contains(g_ui.mx, g_ui.my);
        if (hover) r_.fillRect(x, y, w, h, kHover);
        const float bx = x + 8, by = y + (h - 14) / 2;
        outline(bx, by, 14, 14, kText);
        if (checked) r_.fillRect(bx + 3, by + 3, 8, 8, kSelect);
        text(bx + 24, y + (h - font_.lineHeight()) / 2, label);
        return hover && g_ui.pressed[0];
    }

    // W A S D (held) move the view; Shift: faster. Not while typing, nor with
    // Ctrl or Alt (Ctrl+S saves).
    void panWithKeys(double dt)
    {
        if (!focus_.empty() || dt <= 0) return;
        const auto down = [this](int key) { return glfwGetKey(window_, key) == GLFW_PRESS; };
        if (down(GLFW_KEY_LEFT_CONTROL) || down(GLFW_KEY_RIGHT_CONTROL) || down(GLFW_KEY_LEFT_ALT) ||
            down(GLFW_KEY_RIGHT_ALT))
            return;
        const double dx = (down(GLFW_KEY_D) ? 1 : 0) - (down(GLFW_KEY_A) ? 1 : 0);
        const double dy = (down(GLFW_KEY_S) ? 1 : 0) - (down(GLFW_KEY_W) ? 1 : 0);
        if (dx == 0 && dy == 0) return;
        const bool fast = down(GLFW_KEY_LEFT_SHIFT) || down(GLFW_KEY_RIGHT_SHIFT);
        const double step = (fast ? 2000.0 : 800.0) * dt / zoom_; // screen pixels per second, in level units
        viewX_ += dx * step;
        viewY_ += dy * step;
    }

    // --- Right panel -------------------------------------------------------------------
    void drawPanel()
    {
        r_.fillRect(panel_.x, panel_.y, panel_.w, panel_.h, kPanel);
        static constexpr std::array<std::string_view, 3> kTabs{"Tiles", "Objects", "Level"};
        const float tw = (panel_.w - 16) / 3;
        for (int i = 0; i < 3; ++i)
            if (button(panel_.x + 8 + static_cast<float>(i) * tw, 6, tw - 4, kTabsH - 10, kTabs[static_cast<size_t>(i)], tab_ == i))
                tab_ = i;

        // The selection, always in view.
        const float sy0 = kTabsH + 4;
        r_.fillRect(panel_.x + 8, sy0, panel_.w - 16, 56, kBar);
        drawFitted(selected_, panel_.x + 14, sy0 + 4, 48);
        text(panel_.x + 72, sy0 + 8, std::format("Selected: {}", describe(selected_)));
        text(panel_.x + 72, sy0 + 28, "[ and ] step through the palette", kDim);

        const Rect content{panel_.x, sy0 + 64, panel_.w, panel_.h - (sy0 + 64)};
        r_.setClip(static_cast<int>(content.x), static_cast<int>(content.y), static_cast<int>(content.w),
                   static_cast<int>(content.h));
        const bool over = content.contains(g_ui.mx, g_ui.my) && !underMenu();
        if (over && g_ui.scroll != 0) scroll_[tab_] -= g_ui.scroll * 60;
        float height = 0;
        if (tab_ == 0) height = drawPalette(tiles_, content, 40, over);
        else if (tab_ == 1) height = drawPalette(objects_, content, 64, over);
        else height = drawLevelTab(content);
        scroll_[tab_] = std::clamp(scroll_[tab_], 0.0, std::max(0.0, static_cast<double>(height - content.h + 20)));
        r_.setClip(0, 0, 0, 0);
    }

    // The graphic scaled to fit a size x size square at (x, y).
    void drawFitted(int g, float x, float y, float size, float maxScale = 2.0f)
    {
        if (g == 0) {
            outline(x + 4, y + 4, size - 8, size - 8, kDim);
            r_.fillRect(x + 6, y + size / 2 - 1, size - 12, 2, {0.9f, 0.3f, 0.3f, 1});
            return;
        }
        float x0 = 0, y0 = 0, x1 = smf2::kTileSize, y1 = smf2::kTileSize;
        if (!r_.graphicBounds(g, x0, y0, x1, y1, 0, false)) {
            text(x + 4, y + 4, std::format("{}", g), kDim);
            return;
        }
        const float w = std::max(1.0f, x1 - x0), h = std::max(1.0f, y1 - y0);
        const float s = std::min(maxScale, (size - 6) / std::max(w, h));
        drawCell(g, x + (size - w * s) / 2 - x0 * s, y + (size - h * s) / 2 - y0 * s, s);
    }

    float drawPalette(std::span<const Group> groups, const Rect& area, float cell, bool over)
    {
        const float left = area.x + 10, avail = area.w - 20;
        float y = area.y + 6 - static_cast<float>(scroll_[tab_]);
        const float top = y;
        for (const Group& gr : groups) {
            // A fixed grid fills the width (the cells nearly touching, up to
            // the usual size); a flowing group takes as many columns as fit.
            const bool grid = gr.cols > 0;
            const float pad = grid ? 1.0f : 4.0f;
            const float size = grid ? std::min(cell + 4, avail / static_cast<float>(gr.cols) - pad) : cell;
            const int cols = grid ? gr.cols : std::max(1, static_cast<int>((avail + pad) / (size + pad)));
            text(left, y, gr.title, kDim);
            y += font_.lineHeight() + 4;
            if (grid) r_.fillRect(left - 2, y - 2, static_cast<float>(cols) * (size + pad) + 3, static_cast<float>((gr.graphics.size() + cols - 1) / cols) * (size + pad) + 3,
                                  {0.15f, 0.16f, 0.19f, 1});
            for (size_t i = 0; i < gr.graphics.size(); ++i) {
                const int g = gr.graphics[i];
                if (g < 0) continue; // an empty cell of the grid
                const float x = left + static_cast<float>(i % cols) * (size + pad);
                const float cy = y + static_cast<float>(i / cols) * (size + pad);
                if (cy + size < area.y || cy > area.y + area.h) continue;
                const Rect b{x, cy, size, size};
                const bool hover = over && b.contains(g_ui.mx, g_ui.my);
                r_.fillRect(x, cy, size, size, hover ? kHover : Rgba{0.21f, 0.23f, 0.27f, 1});
                drawFitted(g, x, cy, size, size >= 60 ? 2.5f : grid ? 2.0f : 1.6f);
                if (g == selected_) outline(x, cy, size, size, kSelect, 2);
                if (hover) {
                    hoverText_ = describe(g);
                    if (columnVariant(g, 0)) hoverText_ += ", acts differently by column (see the status bar when placing it)";
                    if (g_ui.pressed[0]) select(g);
                }
            }
            y += static_cast<float>((gr.graphics.size() + cols - 1) / cols) * (size + pad) + 12;
        }
        return y - top;
    }

    float drawLevelTab(const Rect& area)
    {
        const float x = area.x + 14, w = area.w - 28;
        float y = area.y + 8 - static_cast<float>(scroll_[2]);
        const float top = y;
        auto heading = [&](std::string_view s) {
            text(x, y, s, kDim);
            y += font_.lineHeight() + 4;
        };
        auto textRow = [&](std::string_view name, std::string_view id, std::string& value) {
            text(x, y + 4, name);
            if (const auto v = textField(id, x + 110, y, w - 110, value)) {
                snapshot();
                value = *v;
            }
            y += 32;
        };
        heading("About");
        textRow("Name", "name", level_.name);
        textRow("Author", "author", level_.author);
        textRow("Description", "desc", level_.description);
        textRow("Message", "msg", level_.message);
        y += 8;

        auto sizeRow = [&](std::string_view name, int n) {
            text(x, y + 4, name);
            const int cw = level_.layerWidth(n), ch = level_.layerHeight(n);
            const auto nw = intField(std::format("w{}", n), x + 110, y, 80, cw);
            text(x + 198, y + 4, "x");
            const auto nh = intField(std::format("h{}", n), x + 214, y, 80, ch);
            text(x + 302, y + 4, "tiles", kDim);
            if (nw || nh) {
                const int W = std::clamp(nw.value_or(cw), 1, 2000), H = std::clamp(nh.value_or(ch), 1, 2000);
                if (W != cw || H != ch) {
                    snapshot();
                    level_.resize(n, W, H);
                    flash(std::format("Layer {} is now {} x {}", n, W, H));
                }
            }
            y += 32;
        };
        // Add or cut cells at one edge; on layer 1 the entrances, exits and
        // layer 2 move with its cells (LevelCode::extend), and the view too,
        // so nothing seems to move.
        auto edgeRows = [&](std::string_view name, int n) {
            if (n == 2 && (level_.width2 <= 0 || level_.height2 <= 0)) return;
            struct Side {
                std::string_view name, what;
                int left, top, right, bottom;
            };
            static constexpr std::array<Side, 4> kSides{{
                {"Left", "column", 1, 0, 0, 0},
                {"Right", "column", 0, 0, 1, 0},
                {"Top", "row", 0, 1, 0, 0},
                {"Bottom", "row", 0, 0, 0, 1},
            }};
            text(x, y + 4, name);
            const int step = (g_ui.mods & GLFW_MOD_SHIFT) ? 10 : 1;
            for (size_t i = 0; i < kSides.size(); ++i) {
                const Side& s = kSides[i];
                const float sx = x + 110 + static_cast<float>(i % 2) * 150, sy = y + static_cast<float>(i / 2) * 32;
                text(sx, sy + 4, s.name, kDim);
                const std::string tip = std::format("Cut (-) or add (+) a {} at the {} edge (Shift: 10)", s.what,
                                                    i < 2 ? (i == 0 ? "left" : "right") : (i == 2 ? "top" : "bottom"));
                int by = 0;
                if (button(sx + 62, sy, 30, 26, "-", false, tip)) by = -step;
                if (button(sx + 96, sy, 30, 26, "+", false, tip)) by = step;
                if (by == 0) continue;
                snapshot();
                level_.extend(n, s.left * by, s.top * by, s.right * by, s.bottom * by);
                if (n == 1) { // the cells moved in the level: so does the view
                    viewX_ += s.left * by * smf2::kTileSize;
                    viewY_ += s.top * by * smf2::kTileSize;
                }
                if (exSel_ >= level_.exits.size()) {
                    exSel_ = 0;
                    exitSelected_ = false;
                }
                flash(std::format("Layer {}: {} {}{} {} at the {} (now {} x {})", n, std::abs(by), s.what,
                                  std::abs(by) == 1 ? "" : "s", by > 0 ? "added" : "cut", s.name,
                                  level_.layerWidth(n), level_.layerHeight(n)));
            }
            y += 64;
        };
        heading("Size (the fields add or cut cells at the right and bottom)");
        sizeRow("Layer 1", 1);
        sizeRow("Layer 2", 2);
        y += 4;
        heading("Grow or shrink at an edge (Shift: 10 cells)");
        edgeRows("Layer 1", 1);
        edgeRows("Layer 2", 2);
        y += 8;

        auto stepper = [&](std::string_view name, size_t index, int lo, int hi, std::string_view note) {
            text(x, y + 4, name);
            const int v = level_.header.size() > index && std::isfinite(level_.header[index]) ? static_cast<int>(level_.header[index]) : 0;
            int next = v;
            if (button(x + 110, y, 30, 26, "-")) next = std::max(lo, v - 1);
            text(x + 150, y + 4, std::format("{}", v));
            if (button(x + 186, y, 30, 26, "+")) next = std::min(hi, v + 1);
            text(x + 226, y + 4, note, kDim);
            if (next != v) {
                snapshot();
                if (level_.header.size() <= index) level_.header.resize(index + 1, 0);
                level_.header[index] = next;
            }
            y += 32;
        };
        // A header value, with a default for codes that are too short.
        auto headerAt = [&](size_t index, double fallback) {
            return level_.header.size() > index && std::isfinite(level_.header[index]) ? level_.header[index] : fallback;
        };
        auto setHeader = [&](size_t index, double value) {
            snapshot();
            if (level_.header.size() <= index) level_.header.resize(index + 1, 0);
            level_.header[index] = value;
        };
        // A row of buttons choosing one header value.
        auto choice = [&](std::string_view name, size_t index, double fallback,
                          std::initializer_list<std::pair<double, std::string_view>> options, std::string_view tip) {
            text(x, y + 4, name);
            const double v = headerAt(index, fallback);
            float bx = x + 110;
            for (const auto& [value, label] : options) {
                const float bw = font_.width(label) + 16;
                if (button(bx, y, bw, 26, label, v == value, tip) && v != value) setHeader(index, value);
                bx += bw + 4;
            }
            y += 32;
        };

        heading("Settings");
        {
            // Backgrounds 1-9 are the game's; there is no 10; 11 is the custom
            // one (two images by URL in the original game, plain sky here).
            text(x, y + 4, "Background");
            const int v = static_cast<int>(headerAt(0, 1));
            auto step = [](int b, int d) {
                b += d;
                if (b == 10) b += d;
                return std::clamp(b, 1, 11);
            };
            int next = v;
            if (button(x + 110, y, 30, 26, "-")) next = step(v, -1);
            text(x + 150, y + 4, std::format("{}", v));
            if (button(x + 186, y, 30, 26, "+")) next = step(v, 1);
            text(x + 226, y + 4, "11: custom images", kDim);
            if (next != v) {
                setHeader(0, next);
                level_.hasCustomBg = next == 11; // the code carries the URLs only with background 11
            }
            y += 32;
        }
        if (static_cast<int>(headerAt(0, 1)) == 11) {
            for (size_t k = 0; k < 2; ++k) {
                text(x, y + 4, k == 0 ? "Image 1 URL" : "Image 2 URL", kDim);
                if (const auto v = textField(std::format("bgurl{}", k), x + 110, y, w - 110, level_.customBg[k])) {
                    snapshot();
                    level_.customBg[k] = *v;
                    level_.hasCustomBg = true;
                }
                y += 32;
            }
            text(x + 110, y, "PNG, JPG or GIF, 320 x 240 or less", kDim);
            y += font_.lineHeight();
            text(x + 110, y, "(shown by the original game only)", kDim);
            y += font_.lineHeight() + 8;
        }
        stepper("Music", 1, 0, kLastMusic, "0: none");
        choice("Level type", 2, 0, {{0, "Normal"}, {25, "Water"}}, "Water: Mario swims everywhere in the level");
        choice("Mario starts on", 13, 1, {{1, "Layer 1"}, {2, "Layer 2"}},
               "The layer Mario stands on and moves with when the level starts");
        {
            // Layer depths (header [7] and [12]): the higher one is drawn in
            // front. The original editor's defaults are 3 and 2.
            text(x, y + 4, "In front");
            const double d1 = headerAt(7, 3), d2 = headerAt(12, 2);
            const bool oneFront = d1 >= d2;
            float bx = x + 110;
            for (int n = 1; n <= 2; ++n) {
                const std::string label = std::format("Layer {}", n);
                const float bw = font_.width(label) + 16;
                if (button(bx, y, bw, 26, label, oneFront == (n == 1), "Which layer is drawn over the other") &&
                    oneFront != (n == 1)) {
                    snapshot();
                    if (level_.header.size() <= 12) level_.header.resize(13, 0);
                    level_.header[7] = n == 1 ? std::max(d1, d2) : std::min(d1, d2);
                    level_.header[12] = n == 1 ? std::min(d1, d2) : std::max(d1, d2);
                }
                bx += bw + 4;
            }
            y += 32;
        }
        {
            text(x, y + 4, "Layer 2 at");
            for (size_t k = 0; k < 2; ++k) {
                const float fx = x + 110 + static_cast<float>(k) * 100;
                text(fx, y + 4, k == 0 ? "x" : "y", kDim);
                if (const auto v = numberField(k == 0 ? "l2x" : "l2y", fx + 14, y, 70, headerAt(10 + k, 0)))
                    setHeader(10 + k, *v);
            }
            text(x + 310, y + 4, "px", kDim);
            y += 32;
        }
        y += 8;

        heading("Entrances (the level starts at 0; exits lead to them)");
        y = drawEntrances(x, y, w);
        heading("Exits (doors and pipes; the entrance each leads to)");
        y = drawExits(x, y, w);

        heading("Mouse and keys");
        static constexpr std::array<std::string_view, 9> kHelp{"Left: draw   Right: erase   Alt+left: pick",
                                                               "Wheel: zoom   Middle or Space+left drag, W A S D: pan",
                                                               "B pencil  R rectangle  F fill  I pick  E entrances/exits",
                                                               "M select: drag it to move (Ctrl: copy)  Ctrl+C/X/V  Del",
                                                               "L layer  H other layer  G grid  Home fit",
                                                               "T trails   V hitboxes / lines   Left / Right: window",
                                                               "Ctrl+Z / Ctrl+Y undo / redo",
                                                               "Ctrl+N / O / S, Ctrl+Shift+S: files",
                                                               "F5 play, Shift+F5 play from the cursor"};
        for (const std::string_view h : kHelp) {
            text(x, y, h);
            y += font_.lineHeight() + 2;
        }
        return y - top;
    }

    float drawEntrances(float x, float y, float w)
    {
        auto pill = [&](float& bx, float by, std::string_view label, bool active, std::string_view tip) {
            const float bw = font_.width(label) + 16;
            const bool hit = button(bx, by, bw, 24, label, active, tip);
            bx += bw + 4;
            return hit;
        };
        std::optional<size_t> remove, start;
        for (size_t i = 0; i < level_.entrances.size(); ++i) {
            auto& e = level_.entrances[i];
            const bool sel = tool_ == Tool::Entrance && !exitSelected_ && entSel_ == i;
            if (sel) r_.fillRect(x - 6, y - 3, w + 12, 62, {kSelect.r, kSelect.g, kSelect.b, 0.12f});
            text(x, y + 2, i == 0 ? std::string{"0  Start"} : std::format("{}  Entrance", i));
            // The exact position, in level pixels (the top-left of Mario's 14 x 40 box).
            for (int k = 1; k <= 2; ++k) {
                const float fx = x + 96 + static_cast<float>(k - 1) * 84.0f;
                const std::string_view axis = k == 1 ? "x" : "y";
                text(fx, y + 2, axis, kDim);
                if (const auto v = numberField(std::format("ent{}{}", i, axis), fx + 12, y - 3, 64, e[static_cast<size_t>(k)])) {
                    snapshot();
                    level_.entrances[i][static_cast<size_t>(k)] = *v;
                }
            }
            float bx = x + w - 120;
            if (pill(bx, y - 2, "Select", sel, "Select it for the Entrance tool and show it")) {
                entSel_ = i;
                exitSelected_ = false;
                tool_ = Tool::Entrance;
                centreOn(e[1] + 7, e[2] + smf2::kTileSize);
            }
            if (i > 0 && pill(bx, y - 2, "X", false, "Delete it (exits to it then lead to the start)")) remove = i;
            bx = x;
            const float by = y + 26;
            const Arrival* a = arrival(e[0]);
            if (pill(bx, by, a ? std::string{a->name} : std::format("Action {}", static_cast<int>(e[0])), false,
                      "How Mario arrives (click to change): standing, or coming out of a pipe")) {
                // The next one (after an unknown action: the first).
                const auto k = static_cast<size_t>(a ? a - kArrivals.data() + 1 : 0);
                snapshot();
                e[0] = kArrivals[k % kArrivals.size()].action;
            }
            if (pill(bx, by, facesLeft(e) ? "Faces left" : "Faces right", false, "Which way Mario faces (click to change)")) {
                snapshot();
                e[3] = facesLeft(e) ? kFaceRight : kFaceLeft;
            }
            if (pill(bx, by, "Test here", testEntrance_ == i,
                      "Play (F5) and the trails start at this entrance (the level itself still starts at 0)"))
                testEntrance_ = i;
            if (i > 0 && pill(bx, by, "Make start", false, "Make this entrance 0, where the level starts"))
                start = i;
            y += 64;
        }
        float bx = x;
        if (pill(bx, y, "Add entrance", false, "Add an entrance in the middle of the view (or Shift+click with the Entrance tool)")) {
            const auto pos = entrancePosAt(view_.x + view_.w / 2, view_.y + view_.h / 2);
            addEntrance(pos ? *pos : EntrancePos{2 * smf2::kTileSize + kSnapInset, 0});
        }
        if (remove) deleteEntrance(*remove);
        if (start) makeStart(*start);
        return y + 40;
    }

    float drawExits(float x, float y, float w)
    {
        // Set_exit(): 1 and 2 are doors (tiles 248 / 249), 3..6 pipes Mario
        // goes into moving down, up, left, right.
        static constexpr std::array<std::string_view, 7> kKinds{"?",        "Door",       "Door (2)",  "Pipe, down",
                                                                "Pipe, up", "Pipe, left", "Pipe, right"};
        const int n = static_cast<int>(level_.entrances.size());
        std::optional<size_t> remove;
        for (size_t i = 0; i < level_.exits.size(); ++i) {
            auto& ex = level_.exits[i];
            const bool sel = tool_ == Tool::Entrance && exitSelected_ && exSel_ == i;
            if (sel) r_.fillRect(x - 6, y - 3, w + 12, 32, {kSelect.r, kSelect.g, kSelect.b, 0.12f});
            const int kind = std::isfinite(ex[2]) ? std::clamp(static_cast<int>(ex[2]), 0, 6) : 0;
            const int target = std::isfinite(ex[3]) ? static_cast<int>(ex[3]) : 0;
            if (button(x, y, 112, 26, kKinds[static_cast<size_t>(kind)], false, "What the exit is (click to change)")) {
                snapshot();
                ex[2] = kind % 6 + 1;
            }
            const std::string where = std::isfinite(ex[0]) && std::isfinite(ex[1])
                                          ? std::format("{}, {}", static_cast<int>(ex[0]), static_cast<int>(ex[1]))
                                          : std::string{"?"};
            text(x + 120, y + 4, where, kDim);
            text(x + w - 232, y + 4, "to");
            int next = target;
            if (button(x + w - 210, y, 28, 26, "-", false, "Lead to the entrance before")) next = std::max(0, target - 1);
            text(x + w - 174, y + 4, std::format("{}{}", target, target < n ? "" : "?"),
                 target < n ? kText : Rgba{1, 0.4f, 0.4f, 1});
            if (button(x + w - 140, y, 28, 26, "+", false, "Lead to the next entrance")) next = std::min(n - 1, target + 1);
            if (button(x + w - 104, y, 70, 26, "Select", sel, "Select it for the Entrance tool and show it")) {
                exSel_ = i;
                exitSelected_ = true;
                tool_ = Tool::Entrance;
                centreOn((ex[0] + 0.5) * smf2::kTileSize, (ex[1] + 0.5) * smf2::kTileSize);
            }
            if (button(x + w - 28, y, 28, 26, "X", false, "Delete the exit")) remove = i;
            if (next != target) {
                snapshot();
                ex[3] = next;
            }
            y += 32;
        }
        if (button(x, y, font_.width("Add exit") + 16, 24, "Add exit", false,
                   "Add a door in the middle of the view, leading to the selected entrance")) {
            const auto cell = cellAt(view_.x + view_.w / 2, view_.y + view_.h / 2, 1);
            addExit(cell ? cell->first : 2, cell ? cell->second : 2);
        }
        if (remove) deleteExit(*remove);
        return y + 40;
    }

    // Scrolls the view so level pixel (lx, ly) is in its middle.
    void centreOn(double lx, double ly)
    {
        viewX_ = lx - view_.w / 2 / zoom_;
        viewY_ = ly - view_.h / 2 / zoom_;
    }

    // --- Trails ------------------------------------------------------------------------
    double runLength() const { return run_ ? run_->maxFrames / kFps : runSeconds_; }

    void updateTrails()
    {
        if (job_.valid() && job_.wait_for(std::chrono::seconds{0}) == std::future_status::ready)
            run_ = std::make_shared<const TrailRun>(job_.get());
        if (!trails_ || job_.valid() || stroking_ || rectDrag_) return; // a stroke reruns when it ends
        const double now = glfwGetTime();
        if (now < nextTrailCheck_) return;
        nextTrailCheck_ = now + 0.15;
        const int maxFrames = static_cast<int>(runSeconds_ * kFps);
        std::string code = smf2::toString(level_);
        const int entrance = testEntrance_ < level_.entrances.size() ? static_cast<int>(testEntrance_) : 0;
        if (run_ && run_->code == code && smf2::sameHeld(run_->hold, hold_) && run_->suit == suit_ && run_->maxFrames == maxFrames &&
            run_->entrance == entrance)
            return;
        job_ = std::async(std::launch::async, simulateTrails, std::move(code), hold_, suit_, maxFrames, entrance);
    }

    void moveWindow(double by)
    {
        const double w = t1_ - t0_, total = runLength();
        t0_ = std::clamp(t0_ + by, 0.0, std::max(0.0, total - w));
        t1_ = t0_ + w;
    }

    static Rgba trailColour(const Trail& t, size_t i)
    {
        if (t.kind == Trail::Mario) return {1, 1, 1, 1};
        if (t.kind == Trail::Platform) return {0.3f, 0.9f, 1, 1};
        static constexpr std::array<Rgba, 5> kWarm{{{1, 0.32f, 0.28f, 1},
                                                    {1, 0.62f, 0.15f, 1},
                                                    {1, 0.35f, 0.8f, 1},
                                                    {0.95f, 0.88f, 0.2f, 1},
                                                    {0.72f, 0.45f, 1, 1}}};
        return kWarm[i % kWarm.size()];
    }

    void drawTrails()
    {
        if (!trails_ || !run_) return;
        const TrailRun& run = *run_;
        // Only over the level (both layers): what leaves it is gone anyway.
        {
            double lx0 = 0, ly0 = 0, lx1 = level_.width * smf2::kTileSize, ly1 = level_.height * smf2::kTileSize;
            if (level_.width2 > 0 && level_.height2 > 0) {
                lx0 = std::min(lx0, layerOffX(2));
                ly0 = std::min(ly0, layerOffY(2));
                lx1 = std::max(lx1, layerOffX(2) + level_.width2 * smf2::kTileSize);
                ly1 = std::max(ly1, layerOffY(2) + level_.height2 * smf2::kTileSize);
            }
            const float cx0 = std::max(view_.x, sx(lx0)), cy0 = std::max(view_.y, sy(ly0));
            const float cx1 = std::min(view_.x + view_.w, sx(lx1)), cy1 = std::min(view_.y + view_.h, sy(ly1));
            if (cx1 <= cx0 || cy1 <= cy0) return;
            r_.setClip(static_cast<int>(cx0), static_cast<int>(cy0), static_cast<int>(std::ceil(cx1 - cx0)),
                       static_cast<int>(std::ceil(cy1 - cy0)));
        }
        drawTrailLines(run);
        r_.setClip(static_cast<int>(view_.x), static_cast<int>(view_.y), static_cast<int>(view_.w), static_cast<int>(view_.h));
    }

    void drawTrailLines(const TrailRun& run)
    {
        const int F0 = static_cast<int>(std::lround(t0_ * kFps)), F1 = static_cast<int>(std::lround(t1_ * kFps));
        const double vx0 = viewX_, vy0 = viewY_, vx1 = viewX_ + view_.w / zoom_, vy1 = viewY_ + view_.h / zoom_;
        // Older is fainter: the window's start at `low`, its end in full.
        auto fade = [&](int f, float low) {
            return low + (1 - low) * (F1 > F0 ? static_cast<float>(f - F0) / (F1 - F0) : 1.0f);
        };
        // Mario's trail stands out from the rest: brighter, thicker, with a
        // dark halo so it reads over any tiles.
        // Hitboxes: one per frame, outlined; a frame that would draw (almost)
        // the same box as the last one drawn is left out.
        auto boxes = [&](const Trail& t, int a, int b, Rgba c, float alpha, bool mario) {
            float lx = -1e9f, ly = -1e9f, lw = 0, lh = 0;
            for (int f = a; f <= b; ++f) {
                const Trail::Box& k = t.boxes[static_cast<size_t>(f - t.start)];
                const float x = sx(k.x), y = sy(k.y), w = k.w * static_cast<float>(zoom_), h = k.h * static_cast<float>(zoom_);
                if (f < b && std::abs(x - lx) < 1 && std::abs(y - ly) < 1 && std::abs(w - lw) < 1 && std::abs(h - lh) < 1)
                    continue;
                lx = x;
                ly = y;
                lw = w;
                lh = h;
                const float fa = alpha * fade(f, mario ? 0.45f : 0.25f);
                if (mario) {
                    outline(x - 2, y - 2, w + 4, h + 4, {0, 0, 0, 0.55f * fa}, 2);
                    outline(x, y, w, h, {c.r, c.g, c.b, c.a * fa}, 2);
                } else {
                    outline(x, y, w, h, {c.r, c.g, c.b, c.a * fa});
                }
            }
        };
        // Lines: the path of the hitbox's centre, a dark edge under it.
        auto path = [&](const Trail& t, int a, int b, Rgba c, float alpha, bool mario) {
            pathPoints_.clear();
            for (int f = a; f <= b; ++f) {
                const Trail::Box& k = t.boxes[static_cast<size_t>(f - t.start)];
                const float x = sx(k.x + k.w / 2), y = sy(k.y + k.h / 2);
                if (f < b && !pathPoints_.empty() && std::abs(x - pathPoints_.back().x) + std::abs(y - pathPoints_.back().y) < 1.5f)
                    continue;
                pathPoints_.push_back({x, y, f});
            }
            const float width = mario ? 3.0f : 2.0f, low = mario ? 0.45f : 0.25f;
            for (const bool edge : {true, false}) { // all of the edge first, so it never covers the line
                for (size_t i = 1; i < pathPoints_.size(); ++i) {
                    const PathPoint& p = pathPoints_[i - 1];
                    const PathPoint& q = pathPoints_[i];
                    const float fa = alpha * fade(q.f, low);
                    if (edge) r_.line(p.x, p.y, q.x, q.y, width + (mario ? 4.0f : 2.0f), {0, 0, 0, (mario ? 0.6f : 0.35f) * fa});
                    else r_.line(p.x, p.y, q.x, q.y, width, {c.r, c.g, c.b, c.a * fa});
                }
            }
        };
        for (const int pass : {0, 1}) { // Mario last, on top
            for (size_t i = 0; i < run.trails.size(); ++i) {
                const Trail& t = run.trails[i];
                if ((t.kind == Trail::Mario) != (pass == 1) || !show_[t.kind]) continue;
                const int a = std::max(F0, t.start), b = std::min(F1, t.end());
                if (a > b || t.x1 < vx0 - 20 || t.x0 > vx1 + 20 || t.y1 < vy0 - 20 || t.y0 > vy1 + 20) continue;
                const Rgba c = trailColour(t, i);
                const bool mario = t.kind == Trail::Mario;
                if (trailLines_) path(t, a, b, c, mario ? 1.0f : 0.7f, mario);
                else boxes(t, a, b, c, mario ? 1.0f : 0.55f, mario);
                // Where it is at the end of the window: filled, thicker.
                const Trail::Box& k = t.boxes[static_cast<size_t>(b - t.start)];
                const float x = sx(k.x), y = sy(k.y), w = k.w * static_cast<float>(zoom_), h = k.h * static_cast<float>(zoom_);
                r_.fillRect(x, y, w, h, {c.r, c.g, c.b, 0.35f});
                outline(x - 1, y - 1, w + 2, h + 2, {0, 0, 0, 0.8f}, 1);
                outline(x, y, w, h, c, 2);
            }
        }
        if (!show_[Trail::Mario]) return;
        for (const TrailMark& m : run.marks) {
            if (m.frame < F0 || m.frame > F1) continue;
            const float x = sx(m.x), y = sy(m.y);
            if (m.death) {
                for (const float w : {6.0f, 3.0f}) {
                    const Rgba c = w > 4 ? Rgba{0, 0, 0, 0.8f} : Rgba{1, 0.15f, 0.15f, 1};
                    r_.line(x - 8, y - 8, x + 8, y + 8, w, c);
                    r_.line(x - 8, y + 8, x + 8, y - 8, w, c);
                }
                label(x + 10, y - 8, std::format("died {}", seconds(m.frame / kFps)));
            } else {
                outline(x - 8, y - 8, 16, 16, {1, 0.6f, 0.1f, 1}, 3);
                label(x + 10, y - 8, std::format("hit {}", seconds(m.frame / kFps)));
            }
        }
    }

    static std::string seconds(double s) { return std::format("{:.1f} s", s); }

    void drawTimeline()
    {
        if (!trails_) return;
        const Rect& tl = timeline_;
        r_.fillRect(tl.x, tl.y, tl.w, tl.h, kPanel);
        r_.fillRect(tl.x, tl.y, tl.w, 1, {0, 0, 0, 0.6f});

        // Top row: what ran, and the switches (right-aligned).
        float bx = tl.x + tl.w - 8;
        auto rbtn = [&](std::string_view label, bool active, std::string_view tip) {
            const float w = font_.width(label) + 18;
            bx -= w;
            const bool hit = button(bx, tl.y + 6, w, 24, label, active, tip);
            bx -= 4;
            return hit;
        };
        static constexpr std::array kLengths{15, 30, 60, 120, 300};
        if (rbtn(std::format("Run: {} s", runSeconds_), false, "How long the run goes on at most (click to change)")) {
            const auto it = std::ranges::find(kLengths, runSeconds_);
            runSeconds_ = it == kLengths.end() || it + 1 == kLengths.end() ? kLengths[0] : *(it + 1);
        }
        if (rbtn(trailLines_ ? "Style: Lines" : "Style: Hitboxes", false,
                 "Draw the paths as a hitbox per frame or as lines (V; click to change)"))
            trailLines_ = !trailLines_;
        if (rbtn("Platforms", show_[Trail::Platform], "Show the moving platforms' paths (cyan)")) show_[Trail::Platform] ^= true;
        if (rbtn("Enemies", show_[Trail::Enemy], "Show the enemies' paths (warm colours)")) show_[Trail::Enemy] ^= true;
        if (rbtn("Mario", show_[Trail::Mario], "Show Mario's path (white), his hits and where he died")) show_[Trail::Mario] ^= true;

        std::string info = std::format(
            "{}, {} Mario{}: ", smf2::anyHeld(hold_) ? std::format("Holding {}", smf2::heldName(hold_)) : "Nothing held",
            kSuitNames[static_cast<size_t>(suit_ - 1)],
            run_ && run_->entrance ? std::format(" from entrance {}", run_->entrance) : std::string{});
        if (run_)
            std::format_to(std::back_inserter(info), "{} after {}{}", run_->end, seconds(run_->frames / kFps),
                           job_.valid() ? "  (updating)" : "");
        else
            info += "running...";
        std::format_to(std::back_inserter(info), "     showing {} to {}", seconds(t0_), seconds(t1_));
        // Cut to the room left of the switches (a narrow window).
        const float room = bx - (tl.x + 10) - 8;
        if (font_.width(info) > room) {
            while (!info.empty() && font_.width(info) + font_.width("...") > room) info.pop_back();
            info += "...";
        }
        text(tl.x + 10, tl.y + 10, info);

        // The track: the whole run, the window on it.
        const double total = std::max(1.0, runLength());
        t1_ = std::min(t1_, total);
        t0_ = std::clamp(t0_, 0.0, std::max(0.0, t1_ - 0.2));
        const float x0 = tl.x + 12, x1 = tl.x + tl.w - 12, ty = tl.y + 36, th = 16;
        auto X = [&](double t) { return static_cast<float>(x0 + (x1 - x0) * t / total); };
        auto T = [&](double x) { return std::clamp((x - x0) / (x1 - x0) * total, 0.0, total); };
        r_.fillRect(x0, ty, x1 - x0, th, kButton);
        if (run_ && run_->frames < run_->maxFrames) // after the run ended
            r_.fillRect(X(run_->frames / kFps), ty, x1 - X(run_->frames / kFps), th, {0.08f, 0.08f, 0.1f, 1});
        r_.fillRect(X(t0_), ty, std::max(2.0f, X(t1_) - X(t0_)), th, {kActive.r, kActive.g, kActive.b, 0.75f});
        r_.fillRect(X(t0_) - 2, ty - 2, 4, th + 4, kText);
        r_.fillRect(X(t1_) - 2, ty - 2, 4, th + 4, kText);
        if (run_)
            for (const TrailMark& m : run_->marks)
                r_.fillRect(X(m.frame / kFps) - 1, ty, 3, th, m.death ? Rgba{1, 0.15f, 0.15f, 1} : Rgba{1, 0.6f, 0.1f, 1});
        // Ticks every 1, 2, 5, ... s, at least 50 px apart.
        double step = 1;
        for (const double s : {1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0})
            if ((step = s) * (x1 - x0) / total >= 50) break;
        for (double t = 0; t <= total + 1e-9; t += step) {
            r_.fillRect(X(t), ty + th, 1, 4, kDim);
            const std::string s = std::format("{}", static_cast<int>(t));
            text(std::min(X(t) + 2, x1 - font_.width(s)), ty + th + 1, s, kDim);
        }

        // Dragging: the edges resize it, inside moves it, elsewhere draws a new one.
        const Rect track{x0 - 8, ty - 6, x1 - x0 + 16, th + 12};
        const bool over = track.contains(g_ui.mx, g_ui.my) && !underMenu();
        if (over) hoverText_ = "Drag the window, or its edges; drag elsewhere for a new one. Wheel: wider / narrower. Left / Right keys move it. F5 plays from its start.";
        if (over && g_ui.pressed[0]) {
            const double mt = T(g_ui.mx);
            if (std::abs(g_ui.mx - X(t0_)) <= 6) tlDrag_ = 2;
            else if (std::abs(g_ui.mx - X(t1_)) <= 6) tlDrag_ = 3;
            else if (mt > t0_ && mt < t1_) {
                tlDrag_ = 1;
                tlGrab_ = mt - t0_;
            } else {
                tlDrag_ = 4;
                tlGrab_ = mt;
            }
        }
        if (tlDrag_ && g_ui.down[0]) {
            const double mt = T(g_ui.mx), w = t1_ - t0_;
            switch (tlDrag_) {
            case 1: t0_ = std::clamp(mt - tlGrab_, 0.0, total - w); t1_ = t0_ + w; break;
            case 2: t0_ = std::min(mt, t1_ - 0.2); break;
            case 3: t1_ = std::max(mt, t0_ + 0.2); break;
            case 4:
                t0_ = std::min(tlGrab_, mt);
                t1_ = std::max(tlGrab_, mt);
                if (t1_ - t0_ < 0.2) t1_ = std::min(total, t0_ + 0.2);
                break;
            }
        }
        if (!g_ui.down[0]) tlDrag_ = 0;
        if (over && g_ui.scroll != 0) {
            const double mt = T(g_ui.mx), f = std::pow(0.8, g_ui.scroll);
            const double w = std::clamp((t1_ - t0_) * f, 0.2, total);
            const double k = t1_ > t0_ ? (mt - t0_) / (t1_ - t0_) : 0.5; // keep the time under the cursor in place
            t0_ = std::clamp(mt - k * w, 0.0, total - w);
            t1_ = t0_ + w;
        }
    }

    // --- Status bar ----------------------------------------------------------------------
    void drawStatus()
    {
        const float y = static_cast<float>(H_ - kStatusH);
        r_.fillRect(0, y, static_cast<float>(W_), kStatusH, kBar);
        std::string left;
        if (!hoverText_.empty()) {
            left = hoverText_;
        } else if (hoverCell_) {
            const auto [c, r] = *hoverCell_;
            const int here = std::max(0, level_.at(layer_, c, r));
            left = std::format("x {}, y {}   layer {}: {}", c, r, layer_, describe(here));
            if (const Variant* v = columnVariant(here, c)) std::format_to(std::back_inserter(left), ", {}", v->what);
            // What the object about to be placed does in this column.
            if ((tool_ == Tool::Pencil || tool_ == Tool::Rect) && selected_ != here)
                if (const Variant* v = columnVariant(selected_, c))
                    std::format_to(std::back_inserter(left), "      placing {} here: {}", selected_, v->what);
        }
        text(8, y + 5, left);
        std::string right = std::format("{} x {} tiles   zoom {}%", level_.width, level_.height, std::lround(zoom_ * 100));
        if (glfwGetTime() < messageUntil_) right = std::format("{}      {}", message_, right);
        text(static_cast<float>(W_) - font_.width(right) - 10, y + 5, right, kDim);
    }

    GLFWwindow* window_;
    Renderer& r_;
    Font& font_;
    int W_ = 0, H_ = 0;
    Rect view_{}, panel_{};
    long long tick_ = 0;

    LevelCode level_;
    fs::path file_;
    bool dirty_ = false;
    std::deque<LevelCode> undo_;
    std::vector<LevelCode> redo_;

    std::vector<Group> tiles_, objects_;
    std::vector<int> order_; // every palette entry, for [ and ]
    int selected_ = 1;
    int tab_ = 0;
    std::array<double, 3> scroll_{};
    Tool tool_ = Tool::Pencil;
    size_t entSel_ = 0;       // the entrance the Entrance tool moves
    size_t testEntrance_ = 0; // where Play and the trails start
    size_t exSel_ = 0;          // the selected exit, when exitSelected_
    bool exitSelected_ = false; // the Entrance tool moves an exit rather than an entrance
    bool entDrag_ = false, entDragMoved_ = false;
    int layer_ = 1;
    bool showOther_ = true, grid_ = true;
    smf2::Input hold_; // keys held for Play and the trails
    float toolbarH_ = kToolbarH; // grows by a row for each the buttons wrap onto
    bool holdMenu_ = false; // the Hold menu is open
    Rect holdButton_{};     // where its button is (the menu opens under it)
    Rect holdMenuRect_{};   // and the menu, as drawn last frame
    bool inMenu_ = false;   // drawing the menu: its own buttons take the mouse
    double lastFrame_ = 0;  // glfwGetTime() of the last frame, for W A S D
    int suit_ = 1;

    // Trails (see simulateTrails()).
    bool trails_ = false; // off at first: T, the Trails button or --trails
    std::array<bool, 3> show_{true, true, true}; // by Trail::Kind
    bool trailLines_ = false;           // paths as lines instead of hitboxes
    struct PathPoint {
        float x, y;
        int f;
    };
    std::vector<PathPoint> pathPoints_; // drawTrailLines() scratch
    int runSeconds_ = 60;
    std::future<TrailRun> job_;
    std::shared_ptr<const TrailRun> run_; // the last finished run
    double nextTrailCheck_ = 0;
    double t0_ = 0, t1_ = 10; // the time window shown, seconds
    Rect timeline_{};
    int tlDrag_ = 0; // 1 move, 2 start edge, 3 end edge, 4 new window
    double tlGrab_ = 0;

    double zoom_ = 2, viewX_ = 0, viewY_ = 0;
    bool fitPending_ = true;
    std::optional<std::pair<int, int>> hoverCell_;
    // The Select tool: the marked region, what is being moved (lifted out of
    // the level while the mouse drags it) and the clipboard.
    std::optional<Region> sel_;
    std::optional<Clip> floating_; // lifted while dragging
    Clip clipboard_;
    bool marking_ = false;   // dragging out a new region
    bool movePending_ = false, moveCopy_ = false; // pressed in the region; moves once the mouse leaves the cell
    std::pair<int, int> pressCell_{}, grab_{};
    bool panning_ = false;
    int panButton_ = 2;
    double panMx_ = 0, panMy_ = 0, panVX_ = 0, panVY_ = 0;
    bool stroking_ = false, strokeSnapped_ = false;
    int strokeButton_ = 0, strokeValue_ = 0, lastC_ = 0, lastR_ = 0;
    bool rectDrag_ = false;
    int rectButton_ = 0, rectValue_ = 0, rectC_ = 0, rectR_ = 0;

    std::string focus_, editBuf_;
    bool commitPending_ = false;
    std::string hoverText_;
    std::string message_;
    double messageUntil_ = 0;
    std::string title_;
};

// A number option's value; 0 if it is not a number.
double numberArg(std::string_view text) { return smf2::parseNumber<double>(text).value_or(0); }

int run(std::span<const std::string_view> args)
{
    fs::path file = smf2::config::defaultLevelFile();
    fs::path assets = smf2::config::defaultGameDir();
    fs::path shot;
    int startTab = 0;
    smf2::Input startHold;
    bool trailLines = false;
    bool trails = false;
    double window0 = 0, window1 = 10;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        const bool hasValue = i + 1 < args.size();
        if (arg == "--screenshot" && hasValue) {
            shot = args[++i];
        } else if (arg == "--hold" && hasValue) {
            const auto keys = smf2::parseHeld(args[++i]);
            if (!keys) {
                smf2::eprintln("--hold {}: keys are left, right, up, down and carry, joined by '+' (or none)", args[i]);
                return 1;
            }
            startHold = *keys;
        } else if (arg == "--window" && i + 2 < args.size()) {
            window0 = numberArg(args[++i]);
            window1 = numberArg(args[++i]);
        } else if (arg == "--trails") {
            trails = true;
        } else if (arg == "--trail-lines") {
            trailLines = true;
        } else if (arg == "--tab" && hasValue) {
            startTab = smf2::parseNumber<int>(args[++i]).value_or(0);
        } else if (arg == "--assets" && hasValue) {
            assets = args[++i];
        } else {
            file = arg;
        }
    }
    assets = smf2::findGameDir(assets); // the highest version in a folder of versions

    if (!glfwInit()) {
        smf2::eprintln("glfwInit failed");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(1600, 900, "SMF2 level editor", nullptr, nullptr);
    if (!window) {
        smf2::eprintln("could not create an OpenGL 3.3 window");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        smf2::eprintln("glewInit failed");
        glfwTerminate();
        return 1;
    }
    glGetError();
    glfwSetMouseButtonCallback(window, onMouseButton);
    glfwSetScrollCallback(window, onScroll);
    glfwSetCharCallback(window, onChar);
    glfwSetKeyCallback(window, onKey);

    {
        Renderer renderer{assets, smf2::config::kAtlasCache}; // the atlas cache as smf2_play keeps it
        smf2::println("{}", renderer.atlasReport());
        if (!renderer.hasSprites()) smf2::eprintln("no sprites under {}/sprites: tiles show as boxes", assets.string());
        Font font;
        if (!font.build(renderer, 15, L"Segoe UI")) smf2::eprintln("could not build the font");
        Editor editor{window, renderer, font};
        if (!editor.open(file, true)) editor.newLevel();
        editor.setTab(startTab);
        editor.setHold(startHold);
        editor.setWindow(window0, window1);
        editor.setTrails(trails);
        editor.setTrailLines(trailLines);
        int frames = 0;

        while (true) {
            glfwPollEvents();
            if (glfwWindowShouldClose(window)) {
                if (editor.confirmDiscard()) break;
                glfwSetWindowShouldClose(window, GLFW_FALSE);
            }
            glfwGetCursorPos(window, &g_ui.mx, &g_ui.my);
            int w = 0, h = 0;
            glfwGetFramebufferSize(window, &w, &h);
            if (w > 0 && h > 0) {
                editor.frame(w, h);
                if (!shot.empty() && ++frames >= 5 && !editor.trailsPending()) { // with the trails in
                    smf2::render::saveBackBuffer(shot, w, h);
                    break;
                }
                glfwSwapBuffers(window);
            } else {
                glfwWaitEventsTimeout(0.1); // minimized
            }
        }
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

} // namespace
} // namespace smf2::editor

int main(int argc, char** argv)
{
    try {
        const std::vector<std::string_view> args(argv + 1, argv + argc);
        return smf2::editor::run(args);
    } catch (const std::exception& e) {
        smf2::eprintln("error: {}", e.what());
        return 1;
    }
}
