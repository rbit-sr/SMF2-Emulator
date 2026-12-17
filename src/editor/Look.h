// The editor's colours.
#pragma once

#include "render/GlRenderer.h"

namespace smf2::editor {

using Renderer = smf2::render::GlRenderer;
using Rgba = Renderer::Rgba;

constexpr Rgba kBack{0.11f, 0.12f, 0.14f, 1};
constexpr Rgba kPanel{0.15f, 0.16f, 0.19f, 1};
constexpr Rgba kBar{0.19f, 0.20f, 0.24f, 1};
constexpr Rgba kButton{0.25f, 0.27f, 0.32f, 1};
constexpr Rgba kHover{0.33f, 0.36f, 0.43f, 1};
constexpr Rgba kActive{0.24f, 0.45f, 0.78f, 1};
constexpr Rgba kText{0.92f, 0.93f, 0.95f, 1};
constexpr Rgba kDim{0.60f, 0.62f, 0.67f, 1};
constexpr Rgba kSky{0.42f, 0.66f, 0.95f, 1};
constexpr Rgba kSelect{1.0f, 0.85f, 0.2f, 1};

inline Rgba withAlpha(Rgba c, float a) { return {c.r, c.g, c.b, a}; }

} // namespace smf2::editor
