// The single translation unit that instantiates stb_image and
// stb_image_resize2. Their symbols stay private to the media module: this file
// exports nothing and only makes the implementations available to `image.c`
// and `image_resizer.c`. stdio file helpers stay disabled because every image
// reaches stb from memory.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE2_IMPLEMENTATION
#define STBI_NO_STDIO

#include <stb/stb_image.h>
#include <stb/stb_image_resize2.h>
