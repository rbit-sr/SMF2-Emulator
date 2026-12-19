// A simple OpenGL 3.3 renderer for the SMF2 simulation.
//
// It is a pure observer: draw() reads the Game's public state after a step and
// nothing in smf2core knows it exists. Code that only simulates does not link
// this library and pays nothing for it.
//
// Graphics are the original sprites exported from the SWF (see SpriteAssets).
// All of them are loaded at startup into texture atlases, so a frame is
// normally a single draw call and nothing is decoded while playing. Identical
// frames share one spot and each frame is trimmed to its visible pixels, which
// takes the 3300 exported frames (~100 MiB as RGBA) down to a few 2048 x 2048
// pages. The finished atlas (pages plus every sprite's frames, registration
// point, timeline and nested animations) is saved to a cache file and loaded
// from there next time, as long as the files under sprites/, shapes/ and
// scripts/ are unchanged (same names, sizes and modification times). If the sprites folder is missing, or with
// setShowCollision(true), the collision map is drawn as flat shapes instead
// (or on top, as an overlay).
//
// Nested animations: in the SWF many frames (Mario walking, enemies' walk
// cycles, ...) are not pictures but an unnamed sprite placed in the frame,
// which keeps playing on its own while the parent frame is shown. The PNG
// export flattens such a frame to the nested sprite's first frame. When a
// sprite is loaded, each frame is matched pixel for pixel against the first
// frame (as is, or mirrored) of the unnamed multi-frame sprites defined before
// it; a match is drawn as that sprite, advanced one frame per game tick since
// the object entered the parent frame (following the nested sprite's stop() /
// gotoAndPlay() frame scripts). The simulation records when each object entered
// its frame (Entity::frameSince), so the animation runs on while the object is
// off screen, and a new object always starts its own.
#pragma once

#include "SpriteAssets.h"
#include "smf2/Core.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace smf2 {
class Entity;
class Game;
class Layer;
} // namespace smf2

namespace smf2::render {

class GlRenderer {
public:
    // The original's stage size; drawn letterboxed into any framebuffer.
    static constexpr int kScreenWidth = smf2::kStageWidth;
    static constexpr int kScreenHeight = smf2::kStageHeight;

    // Requires a current OpenGL 3.3+ context with GLEW (or another loader)
    // already initialised. assetsDir is the decompiled SMF2/v2.1/ folder (the one
    // with sprites/ and shapes/). Throws std::runtime_error if the shaders fail.
    // cacheFile: where the finished atlas is cached (empty: always build it).
    explicit GlRenderer(const std::filesystem::path& assetsDir, const std::filesystem::path& cacheFile = {});
    ~GlRenderer();
    GlRenderer(const GlRenderer&) = delete;
    GlRenderer& operator=(const GlRenderer&) = delete;

    // False if no sprites were found: only the collision view is available.
    bool hasSprites() const { return assets_.valid(); }

    // How the atlas was made at startup, for a log line: sprites, pages, time,
    // and whether it came from the cache.
    std::string_view atlasReport() const { return atlasReport_; }

    // Draw the collision map (on top of the sprites, translucent).
    void setShowCollision(bool on) { showCollision_ = on; }
    bool showCollision() const { return showCollision_; }

    void draw(const Game& game, int framebufferWidth, int framebufferHeight);

    // --- Free drawing, for tools such as the level editor ------------------
    // Coordinates are framebuffer pixels, origin top-left. What is drawn
    // between beginCanvas() and endCanvas() appears in call order;
    // setClip() limits the following calls to a rectangle.
    struct Rgba {
        float r, g, b, a;
    };
    void beginCanvas(int framebufferWidth, int framebufferHeight, Rgba clear);
    void setClip(int x, int y, int w, int h); // w <= 0: no clip
    void fillRect(float x, float y, float w, float h, Rgba c);
    void line(float x0, float y0, float x1, float y1, float width, Rgba c); // a segment, square ends
    // Graphic `graph` (clip Tyle<graph>: tiles 1..299 and 385..406, objects
    // 300..384) as a level shows it, its 20 x 20 cell's top-left at (x, y),
    // scaled. tick animates tiles the way the game does. column is the cell's
    // column: some objects act by column, and the original editor shows them
    // so. withPath: for objects that turn around their cell, the circle they
    // turn along too. False if there is no picture for it.
    bool drawGraphic(int graph, float x, float y, float scale, long long tick = 0, float alpha = 1, int column = 0,
                     bool withPath = true);
    bool hasGraphic(int graph) { return tileSprite(graph) != nullptr; }
    // Where drawGraphic() puts the graphic's visible pixels, relative to the
    // cell's top-left at scale 1 (objects can be bigger than their cell).
    bool graphicBounds(int graph, float& x0, float& y0, float& x1, float& y1, int column = 0, bool withPath = true);
    // A clip by linkage name at a frame, placed like the game places it for
    // an object whose boxW x boxH box has its top-left at (x, y).
    bool drawSprite(std::string_view linkage, int frame, float x, float y, float boxW, float boxH, float scale,
                    float alpha = 1);
    // Background clip BG<id> as levels show it behind everything, scaled, its
    // left edge `scroll` stage pixels to the left of x, repeated sideways to
    // cover width (framebuffer pixels). False if there is no such clip.
    bool drawBackdrop(int id, float x, float y, float scroll, float scale, float width);
    // A texture of the caller's (such as a font), for textured(). Its texel
    // (0, 0) must be white: flat shapes may sample whichever texture is bound.
    int addTexture(unsigned glTexture);
    void textured(int texture, float x, float y, float w, float h, float u0, float v0, float u1, float v1, Rgba c);
    void endCanvas();

private:
    struct Color {
        float r, g, b, a;
    };
    struct Vertex {
        float x, y;
        float u, v;
        Color c;
    };
    struct Region { // one frame in an atlas page
        int page = 0;
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
        int w = 0, h = 0;          // the frame's PNG size (0: no frame)
        int tx = 0, ty = 0;        // its visible pixels' top-left in the PNG
        int tw = 0, th = 0;        // and their size (0: fully transparent)
        int ax = 0, ay = 0;        // where those pixels are in the page
    };
    struct Sprite;
    struct Nested {                  // a frame that is really an unnamed sprite playing
        const Sprite* clip = nullptr;
        int clipId = 0;              // its DefineSprite id
        bool flip = false;           // placed mirrored (facing the other way)
        int dx = 0, dy = 0;          // its PNG's top-left in the parent PNG
        int under = 0;               // > 0: this frame of the parent is drawn first (the clip is on top of it)
    };
    struct Sprite {
        std::vector<Region> frames; // index 0 is Flash frame 1
        Point origin;               // PNG top-left relative to the registration point
        bool originKnown = false;
        std::vector<Nested> nested; // per frame; empty if no frame is nested
        // Playing on its own from frame 1: the frame shown after t ticks is
        // timeline[t] for t < size, then it loops from loopStart.
        std::vector<int> timeline;
        size_t loopStart = 0;
        int frameAfter(long long ticks) const;
    };
    // An unnamed multi-frame sprite's first frame, cropped to its pixels.
    struct Candidate {
        const SpriteInfo* info = nullptr;
        int canvasW = 0;
        int cropX = 0, cropY = 0; // where the crop sits in the PNG
        Image crop, mirrored;
    };
    struct Page {
        unsigned tex = 0;
        int shelfX = 0, shelfY = 0, shelfH = 0;
        std::vector<unsigned char> pixels; // CPU copy while the atlas is built
    };
    struct SpriteFiles { // everything one sprite needs from disk
        int frames = 0;
        std::vector<Point> size;    // per frame: the PNG's size (0: missing)
        std::vector<Image> visible; // per frame: cropped to its visible pixels
        std::vector<Point> offset;  // where that crop sits in the PNG
        std::vector<Image> images;  // named sprites: the PNGs as they are (for nesting)
        Image first;                // unnamed sprites: frame 1 (a nesting candidate)
        std::optional<Point> origin;
        std::vector<FrameAction> actions;
    };
    struct PendingFrame { // trimmed pixels waiting for a spot in the atlas
        Region* region;
        Image img;
    };
    struct Clip {
        int x = 0, y = 0, w = 0, h = 0; // GL scissor box; w <= 0: none
        bool operator==(const Clip&) const = default;
    };
    struct Batch {
        int page;
        int first;
        int count;
        Clip clip;
        int filter; // Entity::colorFilter of what it draws (-1: none)
    };

    // Assets
    const Sprite* sprite(std::string_view linkage); // nullptr if not exported
    const Sprite* tileSprite(int graph);
    // The picture the editor shows for a map graphic: its clip and frame.
    bool editorPicture(int graph, int column, long long tick, const Sprite*& s, int& frame);
    std::unique_ptr<Sprite> loadSprite(const SpriteInfo& info);
    SpriteFiles readSpriteFiles(const SpriteInfo& info) const; // file I/O only: thread-safe
    void prefetchAll();
    void buildAtlas(const std::filesystem::path& cacheFile);
    void packPending(std::vector<PendingFrame>& pending);
    std::uint64_t assetFingerprint() const;
    bool readCache(const std::filesystem::path& file, std::uint64_t fingerprint);
    void writeCache(const std::filesystem::path& file, std::uint64_t fingerprint) const;
    const Sprite* spriteById(int id); // unnamed sprites, for nesting
    void buildCandidates();
    void findNested(Sprite& s, const SpriteInfo& info, std::span<const Image> images);
    void findNestedOver(Sprite& s, const SpriteInfo& info, std::span<const Image> images);
    bool upload(const Image& img, Region& out); // a trimmed frame into the atlas
    bool place(int w, int h, int& page, int& x, int& y);
    int newPage();

    // Scene
    void drawBackground(const Game& game);
    // A layer's tiles and the clips parented to it, interleaved by Flash depth
    // (tiles sit at py * tile_w + px + 1 - 2^24, so clips moved below them with
    // getNextLowestDepth, such as Piranha plants in pipes, are drawn behind).
    void drawLayerAndClips(const Game& game, const Layer& layer);
    void drawClip(const Layer& layer, const Entity& e, long long tick);
    void drawCollisionLayer(const Layer& layer, float alpha);
    void drawCollisionTile(int map, int graph, float x, float y, float alpha);
    void drawCollisionEntities(const Game& game, float alpha);

    // Placing a clip: frame (1-based, clamped) with its registration point at
    // (x, y). Without a known registration point the image is centred on the
    // bottom edge of the w x h box at (x, y) instead.
    // age: game ticks the clip has shown this frame (drives nested animations).
    void blit(const Sprite& s, int frame, float x, float y, float boxW, float boxH, float alpha = 1,
              long long age = 0);

    // Geometry
    void image(const Region& r, float x, float y, float alpha, bool flip = false);
    void rect(float x, float y, float w, float h, Color c);
    void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, Color c);
    void tri(float x0, float y0, float x1, float y1, float x2, float y2, Color c);
    void vertex(float x, float y, float u, float v, Color c, int page);
    void flush(); // draws verts_ and empties it

    SpriteAssets assets_;
    std::unordered_map<std::string, const Sprite*> sprites_;       // lower-case linkage; null = missing
    std::unordered_map<int, std::unique_ptr<Sprite>> spritesById_; // every sprite; null = no frames
    std::vector<Candidate> candidates_;
    std::unordered_multimap<std::uint64_t, std::pair<size_t, bool>> candidateIndex_; // hash -> (candidate, mirrored)
    bool candidatesBuilt_ = false;
    std::vector<const Sprite*> tiles_;                                 // by graph id
    std::vector<bool> tileLooked_;
    std::vector<Page> pages_;
    bool staging_ = false;                 // building the atlas: pixels go to Page::pixels
    std::vector<PendingFrame>* pending_ = nullptr; // set while building: frames wait here
    std::unordered_map<int, SpriteFiles> prefetched_; // read ahead in parallel while building
    std::string atlasReport_;
    bool showCollision_ = false;

    unsigned program_ = 0;
    int projUniform_ = -1;
    // Canvas: where the stage-pixel drawing code is placed (x' = x0 + x * s).
    float xfX_ = 0, xfY_ = 0, xfS_ = 1;
    int canvasH_ = 0;
    Clip clip_; // applies to the vertices added from now on
    int filter_ = -1; // likewise: the colour matrix (kStarFilters index, -1 none)
    int colorMatrixUniform_ = -1;
    int colorOffsetUniform_ = -1;
    std::vector<unsigned> extTextures_; // addTexture(); batch pages kExtPage + i
    unsigned vao_ = 0;
    unsigned vbo_ = 0;
    size_t vboBytes_ = 0; // allocated size of vbo_: grows, never shrinks
    std::vector<Vertex> verts_; // rebuilt every frame; capacity is kept
    std::vector<Batch> batches_;
    std::vector<const Entity*> order_; // scratch for drawLayerAndClips()
};

} // namespace smf2::render
