// Objects created when a block is bumped.
#pragma once

#include "Entity.h"

namespace smf2 {

// Hit_box: the 3-frame bounce of a bumped block. It knocks objects standing on
// the block upward (Die(5)) and, when done, writes the block's final tile back
// (used block, coin, broken brick, ...).
class HitBox final : public Entity {
public:
    HitBox(Game& game, Layer& parent, double x, double y, int hitType);

    std::string_view clipName() const override { return "Hit_box"; }
    void init() override;
    void ai() override;
    void spritesCol(Entity& other) override;

    // x/y are relative to this layer (the clip is a child of it).
    const Layer& parent() const { return *parent_; }
    int hitType() const { return hitType_; }

private:
    Layer* parent_;
    int hitType_;
    int spawnX_ = 0;
    int spawnY_ = 0;
    int step_ = -1;
};

// Box_object: whatever comes out of the block.
//   1 coin, 2 mushroom, 3 fire flower, 4 feather, 5 star, 6 Yoshi egg,
//   7 message box, 8 growing vine.
// Items 2-6 rise out of the block and then hand over to a sprite this port
// does not simulate yet (reported as a SpawnSprite event).
class BoxObject final : public Entity {
public:
    BoxObject(Game& game, Layer& parent, double x, double y, int boxType);

    std::string_view clipName() const override { return "Box_object"; }
    void init() override;
    void ai() override;

    // x/y are relative to this layer (the clip is a child of it).
    const Layer& parent() const { return *parent_; }
    int boxType() const { return boxType_; }

private:
    void finish();

    Layer* parent_;
    int boxType_;
    int spawnX_ = 0;
    int spawnY_ = 0;
    int timer_ = 0;
    int lockKey_ = 0;
    int vineRow_ = 0; // the original reuses `jump` for this
};

} // namespace smf2
