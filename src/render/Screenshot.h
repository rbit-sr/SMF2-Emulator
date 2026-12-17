// Saving what was drawn, for the --screenshot options of smf2_play and smf2_edit.
#pragma once

#include <filesystem>

namespace smf2::render {

// Reads the back buffer of the current OpenGL context (w x h pixels from the
// bottom-left corner) and writes it to file. The extension picks the format:
// .bmp, .tga or .jpg/.jpeg; anything else is written as PNG.
// Call before swapping buffers. Returns false if the file could not be written.
bool saveBackBuffer(const std::filesystem::path& file, int w, int h);

} // namespace smf2::render
