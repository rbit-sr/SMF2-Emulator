// Shared machinery of the object scripts (enemies, items, projectiles).
//
// Most object scripts are copies of a few functions with different constants:
// the same check_col() probe pattern, the same Level_col(), "is the camera
// near" test, death fall, and so on. Those live here once.
//
// Several scripts replace their own methods at runtime when they die:
//   this.ai = Dead_ai; delete check_col; delete sprites_col; delete update;
// Actor models that with flags: the main loop calls the final Entity hooks,
// which dispatch to the object's live functions or to their replacements.
#pragma once

#include "Entity.h"
#include "Layer.h"
#include "Tiles.h"


namespace smf2 {

class Actor : public Entity {
public:
    explicit Actor(Game& game) : Entity{game} {}

    std::string_view clipName() const override { return clip_; }

    // AS fields many scripts share (set by spawners before init()).
    bool generated = false; // Generated == true: attached by code, not by a tile
    int spawnX = 0; // the tile the object was placed on (see rememberSpawnTile)
    int spawnY = 0;
    int timer = 0;
    int modeAi = 0; // Mode_ai

    // Main-loop hooks (dispatch, see the file comment).
    void ai() final;
    void levelCol() final;
    void spritesCol(Entity& other) final;
    void update() final;

protected:
    // The script's own functions. Defaults: the common Level_col() and nothing else.
    virtual void act() {}                    // ai()
    virtual void deadAct() {}                // Dead_ai(), once ai = Dead_ai
    virtual void collide();                  // Level_col()
    virtual void checkCol(Layer* layer);     // check_col(layer, id)
    virtual void touch(Entity& /*other*/) {} // sprites_col(obj)
    virtual void step() {}                   // update()

    // "this.ai = Dead_ai; delete check_col; delete sprites_col; delete update;"
    void becomeDead(bool keepUpdate = false);
    bool dead() const { return dead_; }
    bool checkColDeleted = false;
    bool spritesColDeleted = false;
    bool updateDeleted = false;

    // --- Common pieces --------------------------------------------------------

    // The standard check_col(): ten probes around the box, with the right edge
    // at x + colRight and the middle probe at x + colMid.
    // With ledgeTurn (red Koopas), a middle floor probe that finds nothing
    // retries without move_x; if that lands, the object stops (spd = 0) so
    // ai() turns it around.
    void probeBox(Layer* layer, bool ledgeTurn = false);
    // _root["Tyle" + L.map[py][px]].<which>(this, px, py): the handler's
    // result, false if the tile has no such handler or this clip is gone.
    bool tileCall(Layer* L, int py, int px, TileFn TileHandlers::*which);
    // The variant of tall objects (big Mario forms): extra side probes at
    // half height, and the left-face probes use x + colRight folded into lx.
    // midY: the middle side probes' offset (default h / 2).
    void probeBoxTall(Layer* layer, double midY = -1);
    int colRight = 19;
    int colMid = 10;
    void setBoxProbes() { colRight = static_cast<int>(w) - 1; colMid = static_cast<int>(w) / 2; }

    // Level_col(): the other layer, the current one, then the default layer.
    void standardLevelCol();

    // The "near the camera" test most ai() functions start with:
    // (_X + ox - camera centre x)^2 < 72900 and the same for y with 52900.
    bool nearCamera(double ox = 10, double oy = 10, double rx2 = 72900, double ry2 = 52900) const;
    bool belowScreen(double margin = 260) const; // _Y > -cam_y + margin

    // sprites_col()'s overlap test against obj's box centre, with this
    // object's centre at (x + move_x + cx, y + move_y + cy) and half sizes rx/ry.
    // Sets dx/dy to this centre minus obj's.
    bool overlaps(const Entity& obj, double cx, double cy, double rx, double ry, double* dx = nullptr,
                  double* dy = nullptr) const;

    // Spawn_x / Spawn_y = the tile under _x / _y, where respawnLater() puts
    // the object back.
    void rememberSpawnTile()
    {
        spawnX = asInt(x / kTileSize);
        spawnY = asInt(y / kTileSize);
    }
    // Frame-1 boilerplate of tile objects (Generated == undefined):
    // spawn cell, clear the level graphic, move above the tiles.
    void claimSpawn();
    // Leaving the screen: put the tile back (unless spawned by code) and go away.
    void respawnLater(int graph);
    // remove_process(this); this.removeMovieClip();
    void vanish();
    // The common Dead_ai() body: fall with gravity (vit up to 10, x += spd),
    // vanish once below the screen. Returns true if the object is gone.
    bool fallDead();

    // Visual clips attached to _root.level (they are processes too).
    void hitStar(double px, double py);
    void explode(double px, double py); // "Explode" + explodefx
    // attachMovie("tyle" + graph) on _root.level at get_depth(0), Generated =
    // true. The caller sets dir and the like before its init() runs.
    Actor* attachObject(int graph, double px, double py);
    // Move(frame_id) of the objects Mario carries: follow the carrier's
    // holding offsets; once X is released, drop, kick or throw (up).
    // kickSetsLr: lr = dir / 8 on a kick (shells). Returns false while held.
    bool carriedMove(int frameId, bool kickSetsLr);
    // sprites_col()'s shared branch for shells and thrown objects:
    //   else if(obj._type < 4 && (obj.dir != 0 || obj.Carrier != null)) { ...; Die(1); }
    // dx is this centre minus obj's. Returns true if it applied.
    bool shellHit(Entity& obj, double dx);
    // Mario touching what he cannot stomp: obj.Die(1), or Die(1) while he has a star.
    void hurtMario(Entity& obj);
    // Key.isDown(38): bounce height after a stomp.
    double stompVit() const;

    // The clip's linkage name (a string literal), for a renderer.
    void setClip(std::string_view name) { clip_ = name; }

private:
    std::string_view clip_;
    bool dead_ = false;
};

} // namespace smf2
