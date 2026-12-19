#include "manotete/engine/platform/keyboard.h"

#include <cstdint>

#include <SDL3/SDL.h>

#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>
#endif

namespace manotete::engine::platform {
namespace {
#ifdef SDL_PLATFORM_ANDROID

constexpr std::uint64_t query_interval_ns = 50'000'000;

/// Reads the height of the input method from the window insets of the activity.
/// The game window is never resized for the keyboard, so the insets are the
/// only place that reports how much of it the keyboard covers.
int android_keyboard_height() {
    auto *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());

    if (env == nullptr) {
        return 0;
    }

    if (env->PushLocalFrame(24) < 0) {
        return 0;
    }

    // SDL hands out the activity as a local reference, so it has to be read
    // inside the frame that releases it.
    auto *activity = static_cast<jobject>(SDL_GetAndroidActivity());

    if (activity == nullptr) {
        env->PopLocalFrame(nullptr);
        return 0;
    }

    auto pending = [env]() {
        if (!env->ExceptionCheck()) {
            return false;
        }

        env->ExceptionClear();
        return true;
    };

    auto read = [&]() -> int {
        jclass activity_class = env->GetObjectClass(activity);

        if (activity_class == nullptr || pending()) {
            return 0;
        }

        const jmethodID get_window = env->GetMethodID(
            activity_class, "getWindow", "()Landroid/view/Window;");

        if (get_window == nullptr || pending()) {
            return 0;
        }

        jobject window = env->CallObjectMethod(activity, get_window);

        if (window == nullptr || pending()) {
            return 0;
        }

        jclass window_class = env->GetObjectClass(window);

        if (window_class == nullptr || pending()) {
            return 0;
        }

        const jmethodID get_decor = env->GetMethodID(
            window_class, "getDecorView", "()Landroid/view/View;");

        if (get_decor == nullptr || pending()) {
            return 0;
        }

        jobject decor = env->CallObjectMethod(window, get_decor);

        if (decor == nullptr || pending()) {
            return 0;
        }

        jclass view_class = env->GetObjectClass(decor);

        if (view_class == nullptr || pending()) {
            return 0;
        }

        const jmethodID get_insets = env->GetMethodID(
            view_class, "getRootWindowInsets", "()Landroid/view/WindowInsets;");

        if (get_insets == nullptr || pending()) {
            return 0;
        }

        jobject insets = env->CallObjectMethod(decor, get_insets);

        if (insets == nullptr || pending()) {
            return 0;
        }

        jclass insets_class = env->GetObjectClass(insets);

        if (insets_class == nullptr || pending()) {
            return 0;
        }

        if (SDL_GetAndroidSDKVersion() < 30) {
            const jmethodID get_bottom = env->GetMethodID(
                insets_class, "getSystemWindowInsetBottom", "()I");

            if (get_bottom == nullptr || pending()) {
                return 0;
            }

            const jint bottom = env->CallIntMethod(insets, get_bottom);

            return pending() ? 0 : static_cast<int>(bottom);
        }

        jclass type_class = env->FindClass("android/view/WindowInsets$Type");

        if (type_class == nullptr || pending()) {
            return 0;
        }

        const jmethodID ime_type_id =
            env->GetStaticMethodID(type_class, "ime", "()I");

        if (ime_type_id == nullptr || pending()) {
            return 0;
        }

        const jint ime_type = env->CallStaticIntMethod(type_class, ime_type_id);

        if (pending()) {
            return 0;
        }

        const jmethodID get_insets_method = env->GetMethodID(
            insets_class, "getInsets", "(I)Landroid/graphics/Insets;");

        if (get_insets_method == nullptr || pending()) {
            return 0;
        }

        jobject ime_insets =
            env->CallObjectMethod(insets, get_insets_method, ime_type);

        if (ime_insets == nullptr || pending()) {
            return 0;
        }

        jclass ime_class = env->FindClass("android/graphics/Insets");

        if (ime_class == nullptr || pending()) {
            return 0;
        }

        const jfieldID get_bottom = env->GetFieldID(ime_class, "bottom", "I");

        if (get_bottom == nullptr || pending()) {
            return 0;
        }

        const jint bottom = env->GetIntField(ime_insets, get_bottom);

        return pending() ? 0 : static_cast<int>(bottom);
    };

    const int height = read();

    env->PopLocalFrame(nullptr);

    return height > 0 ? height : 0;
}

/// Caches the keyboard height because reading it crosses into the activity's
/// Java layer, which is too expensive to repeat every frame. The probe is
/// process-wide state, so it lives in a small state class reached through
/// `instance` rather than as a bare static.
struct keyboard_probe {
    static keyboard_probe &instance() {
        static keyboard_probe probe;
        return probe;
    }

    int height() {
        const std::uint64_t now = SDL_GetTicksNS();

        if (last_query_ns != 0 && now - last_query_ns < query_interval_ns) {
            return cached_height;
        }

        last_query_ns = now;
        cached_height = android_keyboard_height();

        return cached_height;
    }

    std::uint64_t last_query_ns = 0;
    int cached_height = 0;
};

#endif
} // namespace

int on_screen_keyboard_height() {
#ifdef SDL_PLATFORM_ANDROID
    return keyboard_probe::instance().height();
#else
    return 0;
#endif
}
} // namespace manotete::engine::platform
