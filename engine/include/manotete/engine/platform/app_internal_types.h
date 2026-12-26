#ifndef MANOTETE_ENGINE_PLATFORM_APP_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_PLATFORM_APP_INTERNAL_TYPES_H

namespace manotete::engine::platform {
#ifdef _WIN32
/// One icon resource size, bundled so the width and height cannot arrive
/// swapped.
struct icon_side {
    int width = 0;
    int height = 0;
};
#endif
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_APP_INTERNAL_TYPES_H
