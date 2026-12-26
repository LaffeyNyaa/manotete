#ifndef MANOTETE_ENGINE_PLATFORM_KEYBOARD_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_PLATFORM_KEYBOARD_INTERNAL_TYPES_H

#include <SDL3/SDL.h>

#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>
#endif

namespace manotete::engine::platform {
#ifdef SDL_PLATFORM_ANDROID
/// One no-argument JNI call and the class its target belongs to; both handles
/// are null once a lookup or the call throws.
struct jni_step {
    jobject value = nullptr;
    jclass owner = nullptr;
};
#endif
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_KEYBOARD_INTERNAL_TYPES_H
