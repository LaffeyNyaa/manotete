#ifndef MANOTETE_ENGINE_PLATFORM_APP_TYPES_H
#define MANOTETE_ENGINE_PLATFORM_APP_TYPES_H

namespace manotete::engine::platform {
/// The logical and pixel size of the window for one frame, passed to the
/// update and draw callbacks as one block.
struct frame {
    int width;
    int height;
    int pixel_width;
    int pixel_height;
};
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_APP_TYPES_H
