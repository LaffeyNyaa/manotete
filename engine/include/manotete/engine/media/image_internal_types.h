#ifndef MANOTETE_ENGINE_MEDIA_IMAGE_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_MEDIA_IMAGE_INTERNAL_TYPES_H

namespace manotete::engine::media {
/// A pixel area's width and height; one POD because four bare ints in a row let
/// a caller hand width where height belongs.
struct image_extent {
    int width = 0;
    int height = 0;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_IMAGE_INTERNAL_TYPES_H
