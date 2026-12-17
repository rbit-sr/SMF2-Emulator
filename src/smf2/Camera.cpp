#include "Camera.h"

#include "Entity.h"
#include "Layer.h"

namespace smf2 {

namespace {

// Distance from the screen centre beyond the dead zone (0 inside it).
double pastDeadZone(double offset, double zone)
{
    if (offset * offset > zone * zone) {
        return offset >= 0 ? offset - zone : offset + zone;
    }
    return 0;
}

// Reduce delta so cam stays within [-2*lim, 0], i.e. cam + lim in [-lim, lim].
double clampDelta(double cam, double lim, double delta)
{
    const double t = cam + lim + delta;
    if (t * t > lim * lim) {
        delta -= t >= 0 ? t - lim : t + lim;
    }
    return delta;
}

} // namespace

void Camera::move()
{
    switch (type) {
    case 1: type1(); break;
    case 2: type2(); break;
    case 3: type3(); break;
    case 4: type4(); break;
    case 5: type5(); break;
    default: break;
    }
}

void Camera::type1()
{
    if (!obj) return;
    double dx = pastDeadZone(kStageCentreX - (obj->x + camX), 10);
    double dy = pastDeadZone(kStageCentreY - (obj->y - (kTileSize - obj->h) + camY), 50);
    dx = clampDelta(camX, camW - kStageCentreX, dx);
    camX += dx;
    dy = clampDelta(camY, camH - kStageCentreY, dy);
    camY += dy;
    bgDx = dx;
    bgDy = dy;
}

void Camera::type2()
{
    if (!obj) return;
    double dy = pastDeadZone(kStageCentreY - (obj->y - (kTileSize - obj->h) + camY), 50);
    dy = clampDelta(camY, camH - kStageCentreY, dy);
    camX += autoSpd;
    camY += dy;
    // The original does not call BG.BGX here.
}

void Camera::type3()
{
    if (!obj) return;
    double dx = pastDeadZone(kStageCentreX - (obj->x + camX), 10);
    dx = clampDelta(camX, camW - kStageCentreX, dx);
    camX += dx;
    camY += autoVit;
    bgDx = dx;
    bgDy = autoVit;
}

void Camera::type4()
{
    if (!obj) return;
    double dx = kStageCentreX - (obj->x + camX);
    double dy = kStageCentreY - (obj->y + camY);
    dx = clampDelta(camX, camW - kStageCentreX, dx);
    camX += dx;
    dy = clampDelta(camY, camH - kStageCentreY, dy);
    camY += dy;
    // The world map wraps its background every 8px instead of calling BGX.
    bgDx = dx;
    bgDy = dy;
}

void Camera::type5()
{
    camX += autoSpd;
    camY += autoVit;
    bgDx = autoSpd;
    bgDy = autoVit;
}

} // namespace smf2
