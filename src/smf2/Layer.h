// A tile layer: the Layer_type_1 clip (_root.level / _root.level2).
#pragma once

#include "Core.h"

#include <array>
#include <functional>
#include <span>
#include <vector>

namespace smf2 {

inline constexpr int kTileSize = 20;
// Tile cells the stage shows at once: a whole tile more than fits, for the
// partly scrolled-in column and row (17 x 13).
inline constexpr int kStageCols = kStageWidth / kTileSize + 1;
inline constexpr int kStageRows = kStageHeight / kTileSize + 1;

// Map graphics: 1-299 and 385-406 are tiles; 300-384 are objects (enemies,
// items, platforms, auto-scroll, ...), clips with their own scripts that the
// map places like tiles, as the original editor divides them. 0 is an empty
// cell.
inline constexpr int kFirstObjectGraphic = 300;
inline constexpr int kLastObjectGraphic = 384;
inline constexpr int kLastGraphic = 406;
inline constexpr bool isObjectGraphic(int graph)
{
    return graph >= kFirstObjectGraphic && graph <= kLastObjectGraphic;
}

// Returned for map reads outside the layer or of cells the level data leaves empty.
// It mirrors AS2 `undefined`: it never equals a tile id, but `!= 0` is true.
inline constexpr int kUndefinedTile = -1;

// One row of Exit_Param: [tile x, tile y, exit type, target level, target entry].
struct ExitEntry {
    int px = 0;
    int py = 0;
    int type = 0;
    int levelId = 0;
    int entryId = 0;
};

class Layer {
public:
    Layer(int index, double widthPx, double heightPx, double posX, double posY);
    ~Layer(); // hands its cell arrays back for the next layer (see Layer.cpp)
    Layer(const Layer&) = delete;
    Layer& operator=(const Layer&) = delete;

    // Load_map(): remap raw level ids to graphics, then graphics to collision ids.
    void load(std::span<const std::vector<int>> raw, const std::array<int, 4>& switches);

    int mapAt(int py, int px) const;   // collision id ("map")
    int graphAt(int py, int px) const; // graphic id ("graph")
    void setTile(int py, int px, int graph, int map);
    void setGraph(int py, int px, int graph); // graph[py][px] only
    void setMap(int py, int px, int map);

    // Called for each cell the streamed view attaches a clip for (Layer_type_1).
    using AttachFn = std::function<void(Layer& layer, int py, int px, int graph)>;
    void loadLevel(double camX, double camY, const AttachFn& onAttach); // initial window
    void draw(double camX, double camY, const AttachFn& onAttach);      // per-frame streaming

    int index;      // 1 for _root.level, 2 for _root.level2
    double w;       // pixels
    double h;
    int tileW;
    int tileH;
    double posX;
    double posY;
    double spd = 0; // layer motion this frame (moving layers)
    double vit = 0;
    double prevSpd = 0;
    double prevVit = 0;
    int depth = 0;       // Layer_n_Param[8]: stacking order on _root (higher is in front)
    int defaultMode = 0; // Layer_1_Param[6]; only set on the main level
    std::vector<ExitEntry> exits; // only on the main level

    Layer* other = nullptr;        // AS: Layer_2, the other layer
    Layer* defaultLayer = nullptr; // AS: Default_layer; only set on the main level

    double clipX = 0; // the clip's _X / _Y
    double clipY = 0;
    int screenX = 0;  // top-left tile of the streamed window
    int screenY = 0;

private:
    bool inBounds(int py, int px) const;
    std::vector<int> map_;
    std::vector<int> graph_;
};

} // namespace smf2
