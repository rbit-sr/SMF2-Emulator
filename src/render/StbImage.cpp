// The one translation unit that compiles stb_image and stb_image_write.
// Third-party code: keep it out of the project's warning level.
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO // SpriteAssets reads the files itself
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO // Screenshot writes the files itself
#include "stb_image_write.h"

#if defined(_MSC_VER)
#pragma warning(pop)
#endif
