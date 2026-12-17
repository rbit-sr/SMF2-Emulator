#include "Layer.h"

#include "Core.h"
#include "TileTables.h"

#include <algorithm>
#include <array>

namespace smf2 {

namespace {

// The graphic remap in Load_map() (its second array) is the identity except for
// the four switch-palace blocks, which follow the palace state, and 249 -> 373.
int remapGraphic(int raw, const std::array<int, 4>& switches)
{
    if (raw < 0 || raw > 406) {
        return kUndefinedTile;
    }
    if (raw >= 62 && raw <= 65) {
        return switches[static_cast<size_t>(raw - 62)];
    }
    if (raw == 249) {
        return 373;
    }
    return raw;
}

int collisionFor(int graph)
{
    if (graph < 0 || graph >= static_cast<int>(kGraphicToCollision.size())) {
        return kUndefinedTile;
    }
    return kGraphicToCollision[static_cast<size_t>(graph)];
}

// Cell arrays of destroyed layers, kept for the next ones on this thread: a
// big level's arrays are megabytes, and fresh memory of that size comes from
// the OS page by page. smf2_edit's trails load a level again for every run.
thread_local std::vector<std::vector<int>> spareCells;

std::vector<int> takeCells(size_t n, int fill)
{
    if (spareCells.empty()) return std::vector<int>(n, fill);
    std::vector<int> v = std::move(spareCells.back());
    spareCells.pop_back();
    v.assign(n, fill);
    return v;
}

void giveCells(std::vector<int>&& v)
{
    if (v.capacity() >= 4096 && spareCells.size() < 4) spareCells.push_back(std::move(v));
}

} // namespace

Layer::~Layer()
{
    giveCells(std::move(map_));
    giveCells(std::move(graph_));
}

Layer::Layer(int index_, double widthPx, double heightPx, double posX_, double posY_)
    : index{index_},
      w{widthPx},
      h{heightPx},
      tileW{asInt(widthPx / kTileSize)},
      tileH{asInt(heightPx / kTileSize)},
      posX{posX_},
      posY{posY_}
{
    if (tileW < 0) tileW = 0;
    if (tileH < 0) tileH = 0;
    const size_t cells = static_cast<size_t>(tileW) * static_cast<size_t>(tileH);
    map_ = takeCells(cells, kUndefinedTile);
    graph_ = takeCells(cells, kUndefinedTile);
}

void Layer::load(std::span<const std::vector<int>> raw, const std::array<int, 4>& switches)
{
    // Every raw id 0..406 to its graphic and collision, once; anything else
    // (and cells past the data) is undefined. Big generated levels load
    // thousands of times, so this is one pass over the arrays.
    std::array<int, 407> graphOf{}, mapOf{};
    for (int id = 0; id <= 406; ++id) {
        graphOf[static_cast<size_t>(id)] = remapGraphic(id, switches);
        mapOf[static_cast<size_t>(id)] = collisionFor(graphOf[static_cast<size_t>(id)]);
    }
    const int undefGraph = remapGraphic(kUndefinedTile, switches), undefMap = collisionFor(undefGraph);
    auto lookup = [](const std::array<int, 407>& table, int undefined) {
        return [&table, undefined](int id) { return id >= 0 && id <= 406 ? table[static_cast<size_t>(id)] : undefined; };
    };
    const auto width = static_cast<size_t>(tileW);
    for (size_t r = 0; r < static_cast<size_t>(tileH); ++r) {
        const std::span<const int> row = r < raw.size() ? std::span<const int>{raw[r]}.first(std::min(width, raw[r].size()))
                                                        : std::span<const int>{};
        const std::span<int> g = std::span{graph_}.subspan(r * width, width);
        const std::span<int> m = std::span{map_}.subspan(r * width, width);
        std::ranges::transform(row, g.begin(), lookup(graphOf, undefGraph));
        std::ranges::transform(row, m.begin(), lookup(mapOf, undefMap));
        std::ranges::fill(g.subspan(row.size()), undefGraph); // cells past the data
        std::ranges::fill(m.subspan(row.size()), undefMap);
    }
}

bool Layer::inBounds(int py, int px) const
{
    return py >= 0 && px >= 0 && py < tileH && px < tileW;
}

int Layer::mapAt(int py, int px) const
{
    return inBounds(py, px) ? map_[static_cast<size_t>(py) * tileW + px] : kUndefinedTile;
}

int Layer::graphAt(int py, int px) const
{
    return inBounds(py, px) ? graph_[static_cast<size_t>(py) * tileW + px] : kUndefinedTile;
}

void Layer::setTile(int py, int px, int graph, int map)
{
    if (inBounds(py, px)) {
        graph_[static_cast<size_t>(py) * tileW + px] = graph;
        map_[static_cast<size_t>(py) * tileW + px] = map;
    }
}

void Layer::setGraph(int py, int px, int graph)
{
    if (inBounds(py, px)) graph_[static_cast<size_t>(py) * tileW + px] = graph;
}

void Layer::setMap(int py, int px, int map)
{
    if (inBounds(py, px)) {
        map_[static_cast<size_t>(py) * tileW + px] = map;
    }
}

void Layer::loadLevel(double camX, double camY, const AttachFn& onAttach)
{
    clipX = posX + camX;
    clipY = posY + camY;
    const int sx = asInt(-clipX / kTileSize);
    const int sy = asInt(-clipY / kTileSize);
    screenX = sx;
    screenY = sy;
    for (int r = sy; r < sy + kStageRows; ++r)
        for (int c = sx; c < sx + kStageCols; ++c) onAttach(*this, r, c, graphAt(r, c));
}

// Streams one column / row of tile clips as the view moves by a tile. Like the
// original, it handles at most one column and one row per frame, and only the
// "scrolled right" case skips empty cells.
void Layer::draw(double camX, double camY, const AttachFn& onAttach)
{
    clipX = posX + camX;
    clipY = posY + camY;

    const int sx = asInt(-clipX / kTileSize);
    if (sx != screenX) {
        const bool right = sx > screenX;
        screenX = sx;
        const int col = right ? sx + kStageCols - 1 : sx;
        const int top = asInt(-clipY / kTileSize);
        for (int r = top; r < top + kStageRows; ++r)
            if (!right || graphAt(r, col) != 0) onAttach(*this, r, col, graphAt(r, col));
    }

    const int sy = asInt(-clipY / kTileSize);
    if (sy != screenY) {
        const bool down = sy > screenY;
        screenY = sy;
        const int row = down ? sy + kStageRows - 1 : sy;
        const int left = asInt(-clipX / kTileSize);
        for (int c = left; c < left + kStageCols; ++c) onAttach(*this, row, c, graphAt(row, c));
    }
}

} // namespace smf2
