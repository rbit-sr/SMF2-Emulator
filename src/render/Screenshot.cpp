#include "Screenshot.h"

#include <GL/glew.h>

#include "stb_image_write.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <string>
#include <vector>

namespace smf2::render {

namespace {

constexpr int kChannels = 3; // RGB
constexpr int kJpegQuality = 95;

// stb_image_write hands the encoded file over in pieces.
void appendBytes(void* context, void* data, int size)
{
    auto& out = *static_cast<std::vector<unsigned char>*>(context);
    const auto* bytes = static_cast<const unsigned char*>(data);
    out.insert(out.end(), bytes, bytes + size);
}

std::string lowerExtension(const std::filesystem::path& file)
{
    std::string ext = file.extension().string();
    std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

} // namespace

bool saveBackBuffer(const std::filesystem::path& file, int w, int h)
{
    std::vector<unsigned char> pixels(static_cast<size_t>(w) * h * kChannels);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

    // glReadPixels returns the rows bottom-up.
    stbi_flip_vertically_on_write(1);
    std::vector<unsigned char> encoded;
    const std::string ext = lowerExtension(file);
    int ok = 0;
    if (ext == ".bmp")
        ok = stbi_write_bmp_to_func(appendBytes, &encoded, w, h, kChannels, pixels.data());
    else if (ext == ".tga")
        ok = stbi_write_tga_to_func(appendBytes, &encoded, w, h, kChannels, pixels.data());
    else if (ext == ".jpg" || ext == ".jpeg")
        ok = stbi_write_jpg_to_func(appendBytes, &encoded, w, h, kChannels, pixels.data(), kJpegQuality);
    else
        ok = stbi_write_png_to_func(appendBytes, &encoded, w, h, kChannels, pixels.data(), w * kChannels);
    if (!ok) return false;

    std::ofstream out{file, std::ios::binary};
    out.write(reinterpret_cast<const char*>(encoded.data()), static_cast<std::streamsize>(encoded.size()));
    return static_cast<bool>(out);
}

} // namespace smf2::render
