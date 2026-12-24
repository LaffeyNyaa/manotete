#include "manotete/engine/platform/keyboard.h"

#include <cstdint>
#include <mutex>

#include <SDL3/SDL.h>

#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>
#endif

namespace manotete::engine::platform {
namespace {
#ifdef SDL_PLATFORM_ANDROID

constexpr std::uint64_t query_interval_ns = 50'000'000;

/// Clears a pending Java exception and reports that the call failed, so the
/// probe backs out instead of tripping over the pending state later.
bool jni_failed(JNIEnv *env) {
    if (env->ExceptionCheck() == JNI_FALSE) {
        return false;
    }

    env->ExceptionClear();
    return true;
}

/// A null JNI handle or a pending exception both mean the lookup failed; the
/// exception is cleared first so the chain can return safely.
template <typename handle_type>
bool jni_missing(JNIEnv *env, handle_type handle) {
    const bool failed = jni_failed(env);
    return failed || handle == nullptr;
}

/// One no-argument JNI call and the class its target belongs to; both handles
/// are null once a lookup or the call throws.
struct jni_step {
    jobject value = nullptr;
    jclass owner = nullptr;
};

jni_step call_jni_object(JNIEnv *env, jobject target, const char *name,
                         const char *signature) {
    jni_step step;
    step.owner = env->GetObjectClass(target);

    if (jni_missing(env, step.owner)) {
        return {};
    }

    const jmethodID method = env->GetMethodID(step.owner, name, signature);

    if (jni_missing(env, method)) {
        return {};
    }

    step.value = env->CallObjectMethodA(target, method, nullptr);

    if (jni_missing(env, step.value)) {
        return {};
    }

    return step;
}

/// Android 30 moved the keyboard inset into the `WindowInsets` type mask;
/// older releases only exposed the whole system-window bottom inset.
int legacy_keyboard_bottom(JNIEnv *env, jobject insets, jclass insets_class) {
    const jmethodID get_bottom =
        env->GetMethodID(insets_class, "getSystemWindowInsetBottom", "()I");

    if (jni_missing(env, get_bottom)) {
        return 0;
    }

    const jint bottom = env->CallIntMethodA(insets, get_bottom, nullptr);

    return jni_failed(env) ? 0 : static_cast<int>(bottom);
}

int ime_keyboard_bottom(JNIEnv *env, jobject insets, jclass insets_class) {
    const jclass type_class = env->FindClass("android/view/WindowInsets$Type");

    if (jni_missing(env, type_class)) {
        return 0;
    }

    const jmethodID ime_type_id =
        env->GetStaticMethodID(type_class, "ime", "()I");

    if (jni_missing(env, ime_type_id)) {
        return 0;
    }

    const jint ime_type =
        env->CallStaticIntMethodA(type_class, ime_type_id, nullptr);

    if (jni_failed(env)) {
        return 0;
    }

    const jmethodID get_insets = env->GetMethodID(
        insets_class, "getInsets", "(I)Landroid/graphics/Insets;");

    if (jni_missing(env, get_insets)) {
        return 0;
    }

    const jvalue arguments[] = {{.i = ime_type}};

    const jobject ime_insets =
        env->CallObjectMethodA(insets, get_insets, arguments);

    if (jni_missing(env, ime_insets)) {
        return 0;
    }

    const jclass ime_class = env->FindClass("android/graphics/Insets");

    if (jni_missing(env, ime_class)) {
        return 0;
    }

    const jfieldID bottom_field = env->GetFieldID(ime_class, "bottom", "I");

    if (jni_missing(env, bottom_field)) {
        return 0;
    }

    const jint bottom = env->GetIntField(ime_insets, bottom_field);

    return jni_failed(env) ? 0 : static_cast<int>(bottom);
}

/// Reads the height of the input method from the window insets of the activity.
/// The game window is never resized for the keyboard, so the insets are the
/// only place that reports how much of it the keyboard covers.
int android_keyboard_height() {
    auto *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());

    if (env == nullptr || env->PushLocalFrame(24) < 0) {
        return 0;
    }

    // SDL hands out the activity as a local reference, so it has to be read
    // inside the frame that releases it.
    auto *activity = static_cast<jobject>(SDL_GetAndroidActivity());

    if (activity == nullptr) {
        env->PopLocalFrame(nullptr);
        return 0;
    }

    const jni_step window =
        call_jni_object(env, activity, "getWindow", "()Landroid/view/Window;");

    if (window.value == nullptr) {
        env->PopLocalFrame(nullptr);
        return 0;
    }

    const jni_step decor = call_jni_object(env, window.value, "getDecorView",
                                           "()Landroid/view/View;");

    if (decor.value == nullptr) {
        env->PopLocalFrame(nullptr);
        return 0;
    }

    const jni_step insets =
        call_jni_object(env, decor.value, "getRootWindowInsets",
                        "()Landroid/view/WindowInsets;");

    if (insets.value == nullptr) {
        env->PopLocalFrame(nullptr);
        return 0;
    }

    const jclass insets_class = env->GetObjectClass(insets.value);

    if (jni_missing(env, insets_class)) {
        env->PopLocalFrame(nullptr);
        return 0;
    }

    const int bottom =
        SDL_GetAndroidSDKVersion() < 30
            ? legacy_keyboard_bottom(env, insets.value, insets_class)
            : ime_keyboard_bottom(env, insets.value, insets_class);

    env->PopLocalFrame(nullptr);

    return bottom > 0 ? bottom : 0;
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
        const std::scoped_lock lock(mutex);
        const std::uint64_t now = SDL_GetTicksNS();

        if (last_query_ns != 0 && now - last_query_ns < query_interval_ns) {
            return cached_height;
        }

        last_query_ns = now;
        cached_height = android_keyboard_height();

        return cached_height;
    }

    std::mutex mutex;
    std::uint64_t last_query_ns = 0;
    int cached_height = 0;
};

#endif
} // namespace

int keyboard::on_screen_keyboard_height() {
#ifdef SDL_PLATFORM_ANDROID
    return keyboard_probe::instance().height();
#else
    return 0;
#endif
}
} // namespace manotete::engine::platform
