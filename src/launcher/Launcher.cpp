// smf2_launcher: the front end of the SMF2 emulator. A title screen over the
// game's background 9, scrolling, with Play, Level editor, Config and Quit:
//   Play           which level to play in smf2_play (with the options set in
//                  Config):
//                    the clipboard        the level code on the clipboard
//                        (what the level editor exports, the text of
//                        level.txt), checked, written to a temporary file and
//                        played; under the button, the level's name, or
//                        "Invalid clipboard code" in red with the button
//                        greyed out. Enter plays it too, or Level 1 when
//                        the clipboard holds no level.
//                    < N > Play level N   a level from the scripts folder; < and >
//                        (or the Left and Right keys) step through the levels
//                        that are there
//                    Open level file...   a level code file
//   Level editor   smf2_edit (only the Game files options apply)
//   Config         every other option of smf2_play, and the command line
//                  they make
// Back or Escape returns to the title. The programs are started from the
// launcher's folder. level.txt is not played unless chosen as the file.
//
// usage: smf2_launcher [--screenshot FILE] [--screen play|config]
//
// The options are kept in smf2_launcher.cfg next to the executable (written
// on leaving Config, on every launch and on exit). --screenshot draws a few
// frames, saves the window and quits, and --screen starts on the Play or
// Config screen: for checking changes to the launcher.
#include <windows.h> // before GLFW's native header, which includes it too (NOMINMAX: CMakeLists.txt)

#include "common/Console.h"
#include "common/GameDir.h"
#include "common/Numbers.h"
#include "config/DefaultPaths.h"
#include "editor/Font.h"
#include "editor/Look.h"
#include "editor/Platform.h"
#include "render/GlRenderer.h"
#include "render/Screenshot.h"
#include "smf2/Core.h"
#include "smf2/HeldInput.h"
#include "smf2/LevelCode.h"

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace smf2::launcher {
namespace {

namespace fs = std::filesystem;
using namespace smf2::editor; // Renderer, Rgba, the colours, Font, readText, launch, ...

constexpr std::string_view kTitle = "SMF2 emulator";
constexpr int kBackground = 9;           // BG9
constexpr double kScrollSpeed = 24;      // stage pixels per second
constexpr std::string_view kConfigName = "smf2_launcher.cfg";

// ---------------------------------------------------------------------------
// Mouse and keyboard, gathered by the GLFW callbacks and used once per frame
// ---------------------------------------------------------------------------

struct KeyPress {
    int key, mods;
};

struct UiInput {
    double mx = 0, my = 0;
    std::array<bool, 3> pressed{};
    std::string typed;
    std::vector<KeyPress> keys;
} g_ui;

void onMouseButton(GLFWwindow*, int button, int action, int)
{
    if (button >= 0 && button < 3 && action == GLFW_PRESS) g_ui.pressed[static_cast<size_t>(button)] = true;
}

void onChar(GLFWwindow*, unsigned cp)
{
    if (cp >= 32 && cp < 127) g_ui.typed += static_cast<char>(cp);
}

void onKey(GLFWwindow*, int key, int, int action, int mods)
{
    if (action == GLFW_PRESS || action == GLFW_REPEAT) g_ui.keys.push_back({key, mods});
}

// ---------------------------------------------------------------------------
// The options, and smf2_launcher.cfg
// ---------------------------------------------------------------------------

struct Settings {
    // smf2_play
    std::string scripts{smf2::config::defaultGameDir().string()}; // smf2_play finds scripts/ in it
    int levelId = 1;                                        // the Play screen's level number
    std::string levelFile{smf2::config::defaultLevelFile().string()}; // and the file it last opened
    int suit = 1;
    bool hold = false; // --hold at all (with no keys: "none")
    smf2::Input holdKeys;
    int entrance = 0;
    double fps = smf2::kFrameRate;
    double volume = 100;
    bool mute = false;
    bool collision = false;
    std::string record;
    std::string ffmpeg{smf2::config::defaultFfmpeg().string()};
    // smf2_play and smf2_edit
    std::string assets{smf2::config::defaultGameDir().string()};
};

// Calls f(name, member) for every option: what the config file holds.
template <class S, class F>
void eachOption(S& s, F&& f)
{
    f("scripts", s.scripts);
    f("level-id", s.levelId);
    f("level-file", s.levelFile);
    f("suit", s.suit);
    f("hold", s.hold);
    f("hold-keys", s.holdKeys);
    f("entrance", s.entrance);
    f("fps", s.fps);
    f("volume", s.volume);
    f("mute", s.mute);
    f("collision", s.collision);
    f("record", s.record);
    f("ffmpeg", s.ffmpeg);
    f("assets", s.assets);
}

template <class T>
std::string optionText(const T& v)
{
    if constexpr (std::is_same_v<T, smf2::Input>) return smf2::heldName(v);
    else if constexpr (std::is_same_v<T, bool>) return v ? "1" : "0";
    else if constexpr (std::is_same_v<T, std::string>) return v;
    else return std::format("{}", v);
}

template <class T>
void readOption(std::string_view text, T& v)
{
    if constexpr (std::is_same_v<T, smf2::Input>) v = smf2::parseHeld(text).value_or(v);
    else if constexpr (std::is_same_v<T, bool>) v = text == "1";
    else if constexpr (std::is_same_v<T, std::string>) v = text;
    else v = smf2::parseNumber<T>(text).value_or(v);
}

fs::path configFile() { return exeDir() / kConfigName; }

Settings loadSettings()
{
    Settings s;
    const auto text = readText(configFile());
    if (!text) return s;
    for (const auto piece : *text | std::views::split('\n')) {
        std::string_view line{piece.begin(), piece.end()};
        if (line.ends_with('\r')) line.remove_suffix(1);
        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string_view key = line.substr(0, eq), value = line.substr(eq + 1);
        eachOption(s, [&](std::string_view name, auto& member) {
            if (name == key) readOption(value, member);
        });
    }
    // Folders that are gone (the game files were moved): the defaults again.
    const Settings defaults;
    std::error_code ec;
    if (!fs::is_directory(fs::path{s.scripts}, ec)) s.scripts = defaults.scripts;
    if (!fs::is_directory(fs::path{s.assets}, ec)) s.assets = defaults.assets;
    if (!fs::is_regular_file(fs::path{s.ffmpeg}, ec)) s.ffmpeg = defaults.ffmpeg;
    return s;
}

bool saveSettings(const Settings& s)
{
    std::string out;
    eachOption(s, [&](std::string_view name, const auto& member) {
        std::format_to(std::back_inserter(out), "{}={}\n", name, optionText(member));
    });
    return writeText(configFile(), out);
}

// ---------------------------------------------------------------------------
// Command lines
// ---------------------------------------------------------------------------

// A folder or file as an argument: Platform's launch() quotes each argument,
// and a backslash just before the closing quote would escape it.
std::string pathArg(std::string_view s)
{
    std::string p{s};
    while (p.size() > 1 && (p.back() == '\\' || p.back() == '/')) p.pop_back();
    if (p.ends_with(':')) p += "\\."; // a drive's root
    return p;
}

bool samePath(std::string_view a, std::string_view b)
{
    std::error_code ec;
    return fs::path{a}.lexically_normal() == fs::path{b}.lexically_normal() ||
           (!a.empty() && !b.empty() && fs::equivalent(fs::path{a}, fs::path{b}, ec));
}

// --assets, when it is not what the programs use anyway.
void addFileOptions(const Settings& s, std::vector<std::string>& args)
{
    if (!samePath(s.assets, smf2::config::defaultGameDir().string())) {
        args.emplace_back("--assets");
        args.push_back(pathArg(s.assets));
    }
}

// level: a level number or a level code file (always given: without one
// smf2_play would play level.txt).
std::vector<std::string> playerArgs(const Settings& s, std::string_view level)
{
    std::vector<std::string> args{pathArg(s.scripts.empty() ? smf2::config::defaultGameDir().string() : s.scripts),
                                  pathArg(level)};
    const auto option = [&](std::string_view name, std::string value) {
        args.emplace_back(name);
        args.push_back(std::move(value));
    };
    if (s.fps != smf2::kFrameRate) option("--fps", std::format("{:g}", s.fps));
    addFileOptions(s, args);
    if (s.hold) option("--hold", smf2::heldName(s.holdKeys));
    if (s.suit != 1) option("--suit", std::format("{}", s.suit));
    if (s.entrance != 0) option("--entrance", std::format("{}", s.entrance));
    if (s.collision) args.emplace_back("--collision");
    if (s.mute) args.emplace_back("--mute");
    if (s.volume != 100) option("--volume", std::format("{:g}", s.volume));
    if (!s.record.empty()) {
        option("--record", pathArg(s.record));
        if (!samePath(s.ffmpeg, smf2::config::defaultFfmpeg().string())) option("--ffmpeg", pathArg(s.ffmpeg));
    }
    return args;
}

// The editor opens level.txt; only the game files are passed on.
std::vector<std::string> editorArgs(const Settings& s)
{
    std::vector<std::string> args;
    addFileOptions(s, args);
    return args;
}

// The command line as a shell would take it (arguments with spaces quoted).
std::string commandLine(std::string_view exe, std::span<const std::string> args)
{
    std::string out{exe};
    for (const std::string& a : args) {
        if (a.find(' ') == std::string::npos) std::format_to(std::back_inserter(out), " {}", a);
        else std::format_to(std::back_inserter(out), " \"{}\"", a);
    }
    return out;
}

// The level numbers in the scripts folder (its *_Level_<N> folders), sorted.
std::vector<int> levelIds(const fs::path& scripts)
{
    std::vector<int> ids;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator{scripts, ec}) {
        const std::string name = entry.path().filename().string();
        constexpr std::string_view kMark = "_Level_";
        const size_t at = name.rfind(kMark);
        if (at == std::string::npos) continue;
        if (const auto id = smf2::parseNumber<int>(std::string_view{name}.substr(at + kMark.size()))) ids.push_back(*id);
    }
    std::ranges::sort(ids);
    const auto [first, last] = std::ranges::unique(ids);
    ids.erase(first, last);
    return ids;
}

// The level before (step -1) or after (+1) id among ids, going round; id +-
// 1 if there are none.
int stepLevel(std::span<const int> ids, int id, int step)
{
    if (ids.empty()) return std::max(0, id + step);
    if (step > 0) {
        const auto next = std::ranges::upper_bound(ids, id);
        return next == ids.end() ? ids.front() : *next;
    }
    const auto at = std::ranges::lower_bound(ids, id);
    return at == ids.begin() ? ids.back() : *std::prev(at);
}

// ---------------------------------------------------------------------------
// File dialog kinds
// ---------------------------------------------------------------------------

enum class Browse { Folder, OpenLevel, SaveVideo, OpenProgram };

std::optional<fs::path> browse(GLFWwindow* window, Browse kind, const fs::path& current)
{
    switch (kind) {
    case Browse::Folder: return folderDialog(window, current);
    case Browse::OpenLevel: return fileDialog(window, false, current);
    case Browse::SaveVideo:
        return fileDialog(window, true, current, L"Videos (*.mp4)\0*.mp4\0All files\0*.*\0", L"mp4");
    case Browse::OpenProgram:
        return fileDialog(window, false, current, L"Programs (*.exe)\0*.exe\0All files\0*.*\0", L"exe");
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// The launcher
// ---------------------------------------------------------------------------

constexpr std::array<std::string_view, 4> kSuitNames{"Small", "Big", "Fire", "Cape"}; // suits 1..4

class Launcher {
public:
    Launcher(GLFWwindow* window, Renderer& renderer, const Font& font, const Font& menu, const Font& title)
        : window_{window}, r_{renderer}, font_{font}, menu_{menu}, title_{title}, s_{loadSettings()}
    {
    }

    void save() const
    {
        if (!saveSettings(s_)) smf2::eprintln("could not write {}", configFile().string());
    }

    void showScreen(std::string_view name)
    {
        if (name == "play") screen_ = Screen::Play;
        else if (name == "config") screen_ = Screen::Config;
    }

    void frame(int W, int H)
    {
        const double now = glfwGetTime();
        handleKeys();
        checkClipboard(now);

        r_.beginCanvas(W, H, kBack);
        // The title screen: background 9 filling the window's height, drifting left.
        const float scale = static_cast<float>(H) / static_cast<float>(smf2::kStageHeight);
        r_.drawBackdrop(kBackground, 0, 0, static_cast<float>(now * kScrollSpeed), scale, static_cast<float>(W));
        if (screen_ == Screen::Menu) drawMenu(static_cast<float>(W), static_cast<float>(H));
        else if (screen_ == Screen::Play) drawPlayMenu(static_cast<float>(W), static_cast<float>(H));
        else drawConfig(static_cast<float>(W));
        drawStatus(W, H, now);
        r_.endCanvas();

        g_ui.pressed = {};
        g_ui.typed.clear();
        g_ui.keys.clear();
        runPending();
    }

private:
    static constexpr float kMargin = 24, kRowH = 34, kFieldH = 26, kHeaderH = 36, kLabelW = 118, kPad = 14;
    static constexpr float kBrowseW = 84, kLaunchH = 40, kStatusH = 28;
    static constexpr float kMenuW = 340, kMenuH = 54, kMenuGap = 14, kConfigW = 780;
    static constexpr int kPreviewLines = 2;

    struct Rect {
        float x, y, w, h;
        bool contains(double px, double py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    };

    enum class Screen { Menu, Play, Config };
    enum class Action { None, PlayClipboard, PlayLevel, PlayFile, Edit };

    // --- Drawing ---------------------------------------------------------------
    void text(float x, float y, std::string_view s, Rgba c = kText) const { font_.draw(r_, x, y, s, c); }

    void shadowed(const Font& f, float x, float y, std::string_view s, Rgba c, float offset) const
    {
        f.draw(r_, x + offset, y + offset, s, {0, 0, 0, 0.75f});
        f.draw(r_, x, y, s, c);
    }

    // The title centred at y; returns where what is under it starts.
    float drawTitle(float W, float y, bool subtitle) const
    {
        shadowed(title_, (W - title_.width(kTitle)) / 2, y, kTitle, kText, 4);
        y += static_cast<float>(title_.lineHeight());
        if (!subtitle) return y + 8;
        constexpr std::string_view kSub = "Play and edit SMF2 levels";
        shadowed(font_, (W - font_.width(kSub)) / 2, y, kSub, kSelect, 2);
        return y + static_cast<float>(font_.lineHeight());
    }

    void outline(float x, float y, float w, float h, Rgba c) const
    {
        r_.fillRect(x, y, w, 1, c);
        r_.fillRect(x, y + h - 1, w, 1, c);
        r_.fillRect(x, y, 1, h, c);
        r_.fillRect(x + w - 1, y, 1, h, c);
    }

    float midText(float y, float h, const Font* f = nullptr) const
    {
        return y + (h - static_cast<float>((f ? *f : font_).lineHeight())) / 2;
    }

    // A panel's background and title bar; returns where its rows start.
    float panel(float x, float y, float w, float h, std::string_view title) const
    {
        r_.fillRect(x + 4, y + 4, w, h, {0, 0, 0, 0.35f}); // shadow
        r_.fillRect(x, y, w, h, withAlpha(kPanel, 0.93f));
        r_.fillRect(x, y, w, kHeaderH, kBar);
        text(x + kPad, midText(y, kHeaderH), title);
        return y + kHeaderH + 10;
    }

    void label(float x, float y, std::string_view s) const { text(x, midText(y, kFieldH), s, kDim); }

    // --- Widgets ---------------------------------------------------------------
    // enabled = false: greyed out, and clicks do nothing.
    bool button(float x, float y, float w, float h, std::string_view caption, bool active = false,
                Rgba face = kButton, const Font* f = nullptr, Rgba ink = kText, bool enabled = true)
    {
        const Font& font = f ? *f : font_;
        const bool hover = enabled && Rect{x, y, w, h}.contains(g_ui.mx, g_ui.my);
        r_.fillRect(x, y, w, h, !enabled ? kDisabled : active ? kActive : hover ? kHover : face);
        font.draw(r_, x + (w - font.width(caption)) / 2, midText(y, h, &font), caption, enabled ? ink : kDim);
        return hover && g_ui.pressed[0];
    }

    void toggle(float x, float y, float w, std::string_view caption, bool& on)
    {
        if (button(x, y, w, kFieldH, caption, on)) on = !on;
    }

    // One of names, by index (+ first) into value.
    void choice(float x, float y, float w, std::span<const std::string_view> names, int& value, int first = 0)
    {
        const float bw = (w - 4 * static_cast<float>(names.size() - 1)) / static_cast<float>(names.size());
        for (size_t i = 0; i < names.size(); ++i) {
            const int v = static_cast<int>(i) + first;
            if (button(x + static_cast<float>(i) * (bw + 4), y, bw, kFieldH, names[i], value == v)) value = v;
        }
    }

    // A one-line text box; returns the new text when it is committed (Enter or
    // clicking elsewhere) and differs.
    std::optional<std::string> textField(std::string_view id, float x, float y, float w, std::string_view value,
                                         float h = kFieldH, const Font* font = nullptr)
    {
        const Font& ft = font ? *font : font_;
        const bool focused = focus_ == id;
        const bool hover = Rect{x, y, w, h}.contains(g_ui.mx, g_ui.my);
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
        r_.fillRect(x, y, w, h, f ? Rgba{0.10f, 0.11f, 0.13f, 1} : kButton);
        if (f) outline(x, y, w, h, kActive);
        std::string shown{f ? std::string_view{editBuf_} : value};
        while (!shown.empty() && ft.width(shown) > w - 14) shown.erase(0, 1); // the end stays in view
        const float ty = midText(y, h, &ft), lh = static_cast<float>(ft.lineHeight());
        ft.draw(r_, x + 6, ty, shown, kText);
        if (f && std::fmod(glfwGetTime(), 1.0) < 0.6) r_.fillRect(x + 7 + ft.width(shown), ty + 2, 1, lh - 4, kText);
        return result;
    }

    static std::string_view trimmed(std::string_view s)
    {
        constexpr std::string_view kSpace = " \t";
        s.remove_prefix(std::min(s.find_first_not_of(kSpace), s.size()));
        s.remove_suffix(s.size() - std::min(s.find_last_not_of(kSpace) + 1, s.size()));
        return s;
    }

    // A number field kept within [lo, hi]; ints are whole numbers, doubles
    // are shown without trailing zeros.
    template <class T>
    void numberField(std::string_view id, float x, float y, float w, T& value, T lo, T hi, float h = kFieldH,
                     const Font* font = nullptr)
    {
        const auto t = textField(id, x, y, w, std::format("{}", value), h, font);
        if (!t) return;
        const auto v = smf2::parseNumber<T>(trimmed(*t));
        if (!v || !std::isfinite(static_cast<double>(*v))) return say(std::format("Not a number: {}", *t));
        value = std::clamp(*v, lo, hi);
    }

    // label | path field | Browse... ; extraW leaves room at the right.
    void pathRow(std::string_view id, std::string_view caption, std::string& value, Browse kind, float x, float y,
                 float w, float extraW = 0)
    {
        label(x, y, caption);
        const float fx = x + kLabelW, fw = w - kLabelW - kBrowseW - 6 - extraW;
        if (const auto t = textField(id, fx, y, fw, value)) value = std::string{trimmed(*t)};
        if (button(fx + fw + 6, y, kBrowseW, kFieldH, "Browse...")) {
            focus_.clear();
            if (const auto p = browse(window_, kind, fs::path{value})) value = p->string();
        }
    }

    void holdRow(float x, float y, float w, smf2::Input& keys)
    {
        const float bw = (w - 4 * 4) / 5;
        for (size_t i = 0; i < smf2::kHeldKeys.size(); ++i) {
            const auto& [name, field] = smf2::kHeldKeys[i];
            toggle(x + static_cast<float>(i) * (bw + 4), y, bw, name, keys.*field);
        }
    }

    // The command line, wrapped onto up to kPreviewLines lines.
    void preview(float x, float y, float w, std::string_view line) const
    {
        for (int n = 0; n < kPreviewLines && !line.empty(); ++n) {
            size_t take = line.size();
            if (font_.width(line) > w) { // break at the last space that fits
                take = 0;
                for (size_t sp = line.find(' '); sp != std::string_view::npos; sp = line.find(' ', sp + 1)) {
                    if (font_.width(line.substr(0, sp)) > w) break;
                    take = sp;
                }
                if (take == 0) take = line.size();
                if (n == kPreviewLines - 1) take = line.size(); // the rest, cut off by the panel
            }
            std::string shown{line.substr(0, take)};
            while (!shown.empty() && font_.width(shown) > w) shown.pop_back();
            text(x, y + static_cast<float>(n * font_.lineHeight()), shown, kSky);
            line.remove_prefix(take);
            while (line.starts_with(' ')) line.remove_prefix(1);
        }
    }

    float previewHeight() const { return static_cast<float>(kPreviewLines * font_.lineHeight()) + 8; }

    // --- The title screen ---------------------------------------------------------
    // Where a centred column of `items` menu buttons (plus `extra` pixels)
    // starts under the title, which this draws.
    float menuTop(float W, float H, int items, float extra) const
    {
        const float block = static_cast<float>(title_.lineHeight() + font_.lineHeight()) + 40 +
                            static_cast<float>(items) * kMenuH + static_cast<float>(items - 1) * kMenuGap + extra;
        return drawTitle(W, std::max(kMargin, (H - kStatusH - block) / 2), true) + 40;
    }

    // A menu button at (x, y), moving y down to the next one.
    bool menuItem(float x, float& y, float w, std::string_view caption, Rgba face, Rgba ink = kText,
                  bool enabled = true)
    {
        r_.fillRect(x + 4, y + 4, w, kMenuH, {0, 0, 0, 0.35f}); // shadow
        const bool hit = button(x, y, w, kMenuH, caption, false, face, &menu_, ink, enabled);
        y += kMenuH + kMenuGap;
        return hit;
    }

    static constexpr Rgba kMenuFace{kPanel.r, kPanel.g, kPanel.b, 0.93f};
    static constexpr Rgba kDisabled{0.30f, 0.31f, 0.34f, 0.93f};
    static constexpr Rgba kError{1.0f, 0.35f, 0.32f, 1};

    void drawMenu(float W, float H)
    {
        float y = menuTop(W, H, 4, 0);
        const float x = (W - kMenuW) / 2;
        if (menuItem(x, y, kMenuW, "Play", kActive)) open(Screen::Play);
        if (menuItem(x, y, kMenuW, "Level editor", kMenuFace)) pending_ = Action::Edit;
        if (menuItem(x, y, kMenuW, "Config", kMenuFace)) open(Screen::Config);
        if (menuItem(x, y, kMenuW, "Quit", kMenuFace)) glfwSetWindowShouldClose(window_, GLFW_TRUE); // saves on the way out
    }

    const std::vector<int>& levels()
    {
        if (levelIdsFor_ != s_.scripts) {
            levelIdsFor_ = s_.scripts;
            levelIds_ = levelIds(smf2::findScriptsDir(s_.scripts.empty() ? smf2::config::defaultGameDir() : fs::path{s_.scripts}));
        }
        return levelIds_;
    }

    // --- Play: which level ---------------------------------------------------------------
    void drawPlayMenu(float W, float H)
    {
        const float hintH = static_cast<float>(font_.lineHeight()) + 4;
        float y = menuTop(W, H, 4, hintH);
        const float x = (W - kMenuW) / 2;
        const bool valid = clipboardLevel_.has_value();
        if (menuItem(x, y, kMenuW, "Play from clipboard", kActive, kText, valid)) pending_ = Action::PlayClipboard;
        // Under it, the clipboard's level by name (cut to fit).
        std::string hint = clipboardLevel_ ? *clipboardLevel_ : std::string{"Invalid clipboard code"};
        if (font_.width(hint) > W - 2 * kMargin) {
            while (!hint.empty() && font_.width(hint) + font_.width("...") > W - 2 * kMargin) hint.pop_back();
            hint += "...";
        }
        shadowed(font_, (W - font_.width(hint)) / 2, y - kMenuGap + 2, hint, valid ? kText : kError, 1);
        y += hintH;

        // [ < ] [ number ] [ > ] [ Play level N ]
        const std::vector<int>& ids = levels();
        constexpr float kArrowW = 44, kNumberW = 64, kGap = 6;
        r_.fillRect(x + 4, y + 4, kMenuW, kMenuH, {0, 0, 0, 0.35f}); // shadow
        float bx = x;
        if (button(bx, y, kArrowW, kMenuH, "<", false, kMenuFace, &menu_)) s_.levelId = stepLevel(ids, s_.levelId, -1);
        bx += kArrowW + kGap;
        numberField("level-id", bx, y, kNumberW, s_.levelId, 0, 9999, kMenuH, &menu_);
        bx += kNumberW + kGap;
        if (button(bx, y, kArrowW, kMenuH, ">", false, kMenuFace, &menu_)) s_.levelId = stepLevel(ids, s_.levelId, 1);
        bx += kArrowW + kGap;
        // Dimmed for a number the scripts folder has no level for.
        const bool known = ids.empty() || std::ranges::binary_search(ids, s_.levelId);
        if (button(bx, y, x + kMenuW - bx, kMenuH, std::format("Play level {}", s_.levelId), false, kMenuFace, &menu_,
                   known ? kText : kDim))
            pending_ = Action::PlayLevel;
        y += kMenuH + kMenuGap;

        if (menuItem(x, y, kMenuW, "Open level file...", kMenuFace)) pending_ = Action::PlayFile;
        if (menuItem(x, y, kMenuW, "Back", kMenuFace)) back();
    }

    // --- Config: everything smf2_play takes ------------------------------------------
    void drawConfig(float W)
    {
        constexpr int kRows = 10;
        constexpr float kSectionH = 30;
        const float w = std::min(kConfigW, W - 2 * kMargin);
        float x = (W - w) / 2;
        const float top = drawTitle(W, kMargin - 10, false);
        const float h = kHeaderH + 10 + kRows * kRowH + kSectionH + 4 + previewHeight() + kLaunchH + 2 * kPad;
        float row = panel(x, top, w, h, "Config");
        x += kPad;
        const float iw = w - 2 * kPad, fx = x + kLabelW, fw = iw - kLabelW;

        pathRow("scripts", "Scripts folder", s_.scripts, Browse::Folder, x, row, iw);
        row += kRowH;

        label(x, row, "Suit");
        choice(fx, row, fw, kSuitNames, s_.suit, 1);
        row += kRowH;

        label(x, row, "Hold keys");
        toggle(fx, row, 70, "Hold", s_.hold);
        if (s_.hold) holdRow(fx + 78, row, fw - 78, s_.holdKeys);
        else text(fx + 82, midText(row, kFieldH), "off: keyboard only (on with no keys: --hold none)", kDim);
        row += kRowH;

        label(x, row, "Entrance");
        numberField("entrance", fx, row, 70, s_.entrance, 0, 99);
        row += kRowH;

        label(x, row, "FPS");
        numberField("fps", fx, row, 70, s_.fps, 1.0, 1000.0);
        text(fx + 82, midText(row, kFieldH), std::format("simulation steps per second (the game's own: {})", smf2::kFrameRate), kDim);
        row += kRowH;

        label(x, row, "Volume (%)");
        numberField("volume", fx, row, 70, s_.volume, 0.0, 100.0);
        toggle(fx + 100, row, 90, "Mute", s_.mute);
        row += kRowH;

        label(x, row, "Collision");
        toggle(fx, row, 150, "Show overlay", s_.collision);
        text(fx + 162, midText(row, kFieldH), "C toggles it while playing", kDim);
        row += kRowH;

        pathRow("record", "Record video", s_.record, Browse::SaveVideo, x, row, iw);
        row += kRowH;

        pathRow("ffmpeg", "ffmpeg", s_.ffmpeg, Browse::OpenProgram, x, row, iw);
        row += kRowH;

        // The game files: the level editor uses them too.
        text(x, midText(row, kSectionH), "Game files (the level editor uses this too)", kSelect);
        row += kSectionH;
        pathRow("assets", "Assets folder", s_.assets, Browse::Folder, x, row, iw);
        row += kRowH + 4;

        preview(x, row, iw, commandLine("smf2_play", playerArgs(s_, "LEVEL")));
        row += previewHeight();

        if (button(x, row, iw, kLaunchH, "Back", false, kActive)) back();
    }

    void open(Screen screen)
    {
        focus_.clear();
        screen_ = screen;
    }

    void back()
    {
        open(Screen::Menu);
        save();
    }

    void drawStatus(int W, int H, double now)
    {
        const float y = static_cast<float>(H) - kStatusH;
        r_.fillRect(0, y, static_cast<float>(W), kStatusH, withAlpha(kBar, 0.92f));
        const bool fresh = !status_.empty() && now - statusTime_ < 8;
        std::string idle = clipboardLevel_ ? std::format("The clipboard holds the level \"{}\"", *clipboardLevel_)
                                           : std::string{"The clipboard holds no level code"};
        text(kMargin, midText(y, kStatusH), fresh ? status_ : idle, fresh ? kText : kDim);
    }

    void say(std::string message)
    {
        smf2::println("{}", message);
        status_ = std::move(message);
        statusTime_ = glfwGetTime();
    }

    // --- Keys --------------------------------------------------------------------
    void handleKeys()
    {
        if (focus_.empty()) {
            const auto pressed = [](int key) {
                return std::ranges::any_of(g_ui.keys, [key](const KeyPress& k) { return k.key == key; });
            };
            if (pressed(GLFW_KEY_ESCAPE) && screen_ != Screen::Menu) back();
            else if ((pressed(GLFW_KEY_ENTER) || pressed(GLFW_KEY_KP_ENTER)) && screen_ == Screen::Play)
                pending_ = Action::PlayClipboard;
            else if (screen_ == Screen::Play && (pressed(GLFW_KEY_LEFT) || pressed(GLFW_KEY_RIGHT)))
                s_.levelId = stepLevel(levels(), s_.levelId, pressed(GLFW_KEY_LEFT) ? -1 : 1);
            return;
        }
        editBuf_ += g_ui.typed;
        for (const KeyPress& k : g_ui.keys) {
            if (k.key == GLFW_KEY_BACKSPACE && !editBuf_.empty()) editBuf_.pop_back();
            else if (k.key == GLFW_KEY_ENTER || k.key == GLFW_KEY_KP_ENTER || k.key == GLFW_KEY_TAB) commitPending_ = true;
            else if (k.key == GLFW_KEY_ESCAPE) focus_.clear();
            else if (k.key == GLFW_KEY_V && (k.mods & GLFW_MOD_CONTROL)) {
                if (const char* c = glfwGetClipboardString(window_)) {
                    const std::string_view paste{c};
                    std::ranges::copy_if(paste.substr(0, paste.find_first_of("\r\n")), std::back_inserter(editBuf_),
                                         [](char ch) { return ch >= 32 && ch < 127; });
                }
            }
        }
    }

    // --- The clipboard -------------------------------------------------------------
    // The clipboard's level code, checked; err says why it is not one.
    std::optional<smf2::LevelCode> clipboardCode(std::string* err) const
    {
        const char* c = glfwGetClipboardString(window_);
        if (!c) {
            if (err) *err = "there is no text on the clipboard";
            return std::nullopt;
        }
        std::string_view code{c};
        constexpr std::string_view kSpace = " \t\r\n";
        code.remove_prefix(std::min(code.find_first_not_of(kSpace), code.size()));
        code.remove_suffix(code.size() - std::min(code.find_last_not_of(kSpace) + 1, code.size()));
        if (code.empty()) {
            if (err) *err = "the clipboard is empty";
            return std::nullopt;
        }
        return smf2::parseLevelCodeExact(code, err);
    }

    // Keeps the clipboard button's "(W x H)" up to date, once a second.
    void checkClipboard(double now)
    {
        if (now - clipboardChecked_ < 1) return;
        clipboardChecked_ = now;
        const auto level = clipboardCode(nullptr);
        if (!level) clipboardLevel_.reset();
        else clipboardLevel_ = level->name.empty() ? "Untitled level" : level->name;
    }

    // --- Starting the programs -------------------------------------------------------
    void runPending()
    {
        const Action a = std::exchange(pending_, Action::None);
        if (a == Action::None) return;
        if (a == Action::PlayFile) {
            const auto file = fileDialog(window_, false, fs::path{s_.levelFile});
            if (!file) return;
            s_.levelFile = file->string();
        }
        save();
        switch (a) {
        case Action::PlayClipboard: {
            std::string err;
            const auto level = clipboardCode(&err);
            if (!level) {
                start("smf2_play", playerArgs(s_, "1"), std::format("No level on the clipboard ({}): playing Level 1", err));
                return;
            }
            const fs::path tmp = fs::temp_directory_path() / "smf2_launcher_clipboard.txt";
            if (!writeText(tmp, smf2::toString(*level))) return say(std::format("Could not write {}", tmp.string()));
            start("smf2_play", playerArgs(s_, tmp.string()),
                  std::format("Playing the clipboard's level ({} x {})", level->width, level->height));
            return;
        }
        case Action::PlayLevel:
            start("smf2_play", playerArgs(s_, std::format("{}", s_.levelId)), std::format("Playing Level {}", s_.levelId));
            return;
        case Action::PlayFile:
            start("smf2_play", playerArgs(s_, s_.levelFile), std::format("Playing {}", s_.levelFile));
            return;
        case Action::Edit: start("smf2_edit", editorArgs(s_), "Editing"); return;
        case Action::None: return;
        }
    }

    void start(std::string_view program, std::span<const std::string> args, std::string_view what)
    {
        const fs::path exe = exeDir() / std::format("{}.exe", program);
        std::error_code ec;
        if (!fs::exists(exe, ec)) return say(std::format("{} is missing: build it first", exe.string()));
        std::vector<std::wstring> wide;
        std::ranges::transform(args, std::back_inserter(wide), [](const std::string& a) { return fs::path{a}.wstring(); });
        if (!launch(exe, wide)) return say(std::format("Could not start {}", exe.string()));
        say(std::format("{}: {}", what, commandLine(program, args)));
    }

    GLFWwindow* window_;
    Renderer& r_;
    const Font& font_;
    const Font& menu_;
    const Font& title_;
    Settings s_;
    std::string focus_, editBuf_;
    bool commitPending_ = false;
    Action pending_ = Action::None;
    Screen screen_ = Screen::Menu;
    std::string status_;
    double statusTime_ = -100;
    std::optional<std::string> clipboardLevel_; // the clipboard's level's name
    // The scripts folder's level numbers, and the folder they are for.
    std::vector<int> levelIds_;
    std::string levelIdsFor_{"?"};
    double clipboardChecked_ = -100;
};

int run(std::span<const std::string_view> args)
{
    fs::path shot;
    std::string_view screen;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--screenshot" && i + 1 < args.size()) {
            shot = args[++i];
        } else if (args[i] == "--screen" && i + 1 < args.size()) {
            screen = args[++i];
        } else {
            smf2::eprintln("usage: smf2_launcher [--screenshot FILE] [--screen play|config]");
            return 1;
        }
    }
    // The renderer reads the assets the Game files panel names.
    const Settings start = loadSettings();
    const fs::path assets = smf2::findGameDir(start.assets);

    if (!glfwInit()) {
        smf2::eprintln("glfwInit failed");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    const std::string title{kTitle};
    GLFWwindow* window = glfwCreateWindow(1024, 800, title.c_str(), nullptr, nullptr);
    if (!window) {
        smf2::eprintln("could not create an OpenGL 3.3 window");
        glfwTerminate();
        return 1;
    }
    glfwSetWindowSizeLimits(window, 860, 780, GLFW_DONT_CARE, GLFW_DONT_CARE);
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
    glfwSetCharCallback(window, onChar);
    glfwSetKeyCallback(window, onKey);

    {
        Renderer renderer{assets, smf2::config::kAtlasCache};
        smf2::println("{}", renderer.atlasReport());
        if (!renderer.hasSprites()) smf2::eprintln("no sprites under {}/sprites: no background", assets.string());
        Font font, menu, big;
        if (!font.build(renderer, 15, L"Segoe UI") || !menu.build(renderer, 22, L"Segoe UI Semibold", 600) ||
            !big.build(renderer, 64, L"Segoe UI Black", 900))
            smf2::eprintln("could not build the fonts");
        Launcher launcher{window, renderer, font, menu, big};
        launcher.showScreen(screen);
        int frames = 0;
        while (!glfwWindowShouldClose(window)) {
            glfwPollEvents();
            glfwGetCursorPos(window, &g_ui.mx, &g_ui.my);
            int w = 0, h = 0;
            glfwGetFramebufferSize(window, &w, &h);
            if (w > 0 && h > 0) {
                launcher.frame(w, h);
                if (!shot.empty() && ++frames >= 3) {
                    smf2::render::saveBackBuffer(shot, w, h);
                    break;
                }
                glfwSwapBuffers(window);
            } else {
                glfwWaitEventsTimeout(0.1); // minimized
            }
        }
        if (shot.empty()) launcher.save();
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

} // namespace
} // namespace smf2::launcher

int main(int argc, char** argv)
{
    try {
        const std::vector<std::string_view> args(argv + 1, argv + argc);
        return smf2::launcher::run(args);
    } catch (const std::exception& e) {
        smf2::eprintln("error: {}", e.what());
        return 1;
    }
}
