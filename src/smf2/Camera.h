// _root.Cam: scrolls the layers to follow cam_obj (or auto-scrolls).
#pragma once

namespace smf2 {

class Entity;

// The screen is the stage (kStageWidth x kStageHeight). camX/camY are (non-positive) scroll offsets added to
// every layer's clip position; camW/camH are half the scrollable area.
struct Camera {
    double camX = 0;
    double camY = 0;
    double camW = 0;
    double camH = 0;
    double autoSpd = 0;
    double autoVit = 0;
    int type = 0; // Cam.Move = Cam["Type_" + type]; 0 = the initial no-op
    Entity* obj = nullptr; // cam_obj (normally the player); non-owning, Game nulls it when the object dies

    double bgDx = 0; // last BG.BGX(dx, dy) parallax request, for a renderer
    double bgDy = 0;

    void move();
    void type1(); // follow X and Y with a dead zone
    void type2(); // auto-scroll X, follow Y
    void type3(); // follow X, auto-scroll Y
    void type4(); // follow exactly (world map)
    void type5(); // auto-scroll both
};

} // namespace smf2
