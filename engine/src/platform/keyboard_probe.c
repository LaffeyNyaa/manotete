#include "manotete/engine/platform/keyboard_probe.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <threads.h>

#include <SDL3/SDL.h>

#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>
#endif

struct mano_keyboard_probe {
    int cached_height;

#ifdef SDL_PLATFORM_ANDROID
    mtx_t mutex;
    uint64_t last_query_ns;
#endif
};

#ifdef SDL_PLATFORM_ANDROID
static const uint64_t QUERY_INTERVAL_NS = 50000000U;

static bool jni_failed(JNIEnv *env) {
    if ((*env)->ExceptionCheck(env) == JNI_FALSE) {
        return false;
    }

    (*env)->ExceptionClear(env);
    return true;
}

static bool jni_missing(JNIEnv *env, const void *handle) {
    return jni_failed(env) || handle == NULL;
}

static jobject call_jni_object(JNIEnv *env, jobject target, const char *name,
                               const char *signature, jclass *owner_out) {
    *owner_out = (*env)->GetObjectClass(env, target);

    if (jni_missing(env, *owner_out)) {
        return NULL;
    }

    const jmethodID method =
        (*env)->GetMethodID(env, *owner_out, name, signature);

    if (jni_missing(env, method)) {
        return NULL;
    }

    jobject value = (*env)->CallObjectMethodA(env, target, method, NULL);

    if (jni_missing(env, value)) {
        return NULL;
    }

    return value;
}

static int legacy_keyboard_bottom(JNIEnv *env, jobject insets,
                                  jclass insets_class) {
    const jmethodID get_bottom = (*env)->GetMethodID(
        env, insets_class, "getSystemWindowInsetBottom", "()I");

    if (jni_missing(env, get_bottom)) {
        return 0;
    }

    const jint bottom = (*env)->CallIntMethodA(env, insets, get_bottom, NULL);

    return jni_failed(env) ? 0 : (int)bottom;
}

static int ime_keyboard_bottom(JNIEnv *env, jobject insets,
                               jclass insets_class) {
    const jclass type_class =
        (*env)->FindClass(env, "android/view/WindowInsets$Type");

    if (jni_missing(env, type_class)) {
        return 0;
    }

    const jmethodID ime_type_id =
        (*env)->GetStaticMethodID(env, type_class, "ime", "()I");

    if (jni_missing(env, ime_type_id)) {
        return 0;
    }

    const jint ime_type =
        (*env)->CallStaticIntMethodA(env, type_class, ime_type_id, NULL);

    if (jni_failed(env)) {
        return 0;
    }

    const jmethodID get_insets = (*env)->GetMethodID(
        env, insets_class, "getInsets", "(I)Landroid/graphics/Insets;");

    if (jni_missing(env, get_insets)) {
        return 0;
    }

    jvalue argument;
    argument.i = ime_type;

    const jobject ime_insets =
        (*env)->CallObjectMethodA(env, insets, get_insets, &argument);

    if (jni_missing(env, ime_insets)) {
        return 0;
    }

    const jclass ime_class = (*env)->FindClass(env, "android/graphics/Insets");

    if (jni_missing(env, ime_class)) {
        return 0;
    }

    const jfieldID bottom_field =
        (*env)->GetFieldID(env, ime_class, "bottom", "I");

    if (jni_missing(env, bottom_field)) {
        return 0;
    }

    const jint bottom = (*env)->GetIntField(env, ime_insets, bottom_field);

    return jni_failed(env) ? 0 : (int)bottom;
}

static int android_keyboard_height(void) {
    JNIEnv *env = SDL_GetAndroidJNIEnv();

    if (env == NULL || (*env)->PushLocalFrame(env, 24) < 0) {
        return 0;
    }

    // SDL hands out the activity as a local reference, so it has to be read
    // inside the frame that releases it.
    jobject activity = SDL_GetAndroidActivity();

    if (activity == NULL) {
        (*env)->PopLocalFrame(env, NULL);
        return 0;
    }

    jclass window_owner = NULL;

    const jobject window = call_jni_object(
        env, activity, "getWindow", "()Landroid/view/Window;", &window_owner);

    if (window == NULL) {
        (*env)->PopLocalFrame(env, NULL);
        return 0;
    }

    jclass decor_owner = NULL;

    const jobject decor = call_jni_object(
        env, window, "getDecorView", "()Landroid/view/View;", &decor_owner);

    if (decor == NULL) {
        (*env)->PopLocalFrame(env, NULL);
        return 0;
    }

    jclass insets_owner = NULL;

    const jobject insets =
        call_jni_object(env, decor, "getRootWindowInsets",
                        "()Landroid/view/WindowInsets;", &insets_owner);

    if (insets == NULL) {
        (*env)->PopLocalFrame(env, NULL);
        return 0;
    }

    const jclass insets_class = (*env)->GetObjectClass(env, insets);

    if (jni_missing(env, insets_class)) {
        (*env)->PopLocalFrame(env, NULL);
        return 0;
    }

    const int bottom = SDL_GetAndroidSDKVersion() < 30
                           ? legacy_keyboard_bottom(env, insets, insets_class)
                           : ime_keyboard_bottom(env, insets, insets_class);

    (*env)->PopLocalFrame(env, NULL);

    return bottom > 0 ? bottom : 0;
}
#endif

mano_keyboard_probe_t *mano_keyboard_probe_create(void) {
    mano_keyboard_probe_t *probe = calloc(1U, sizeof(mano_keyboard_probe_t));

    if (probe == NULL) {
        return NULL;
    }

#ifdef SDL_PLATFORM_ANDROID
    if (mtx_init(&probe->mutex, mtx_plain) != thrd_success) {
        free(probe);
        return NULL;
    }
#endif

    return probe;
}

void mano_keyboard_probe_destroy(mano_keyboard_probe_t *probe) {
    if (probe == NULL) {
        return;
    }

#ifdef SDL_PLATFORM_ANDROID
    mtx_destroy(&probe->mutex);
#endif

    free(probe);
}

// The process-wide probe, created once behind a gate so the Java-layer cache is
// shared by every caller rather than duplicated per frame.
typedef struct mano_keyboard_probe_slot {
    once_flag once;
    mano_keyboard_probe_t *value;
} mano_keyboard_probe_slot_t;

static mano_keyboard_probe_slot_t *keyboard_probe_slot(void) {
    static mano_keyboard_probe_slot_t slot = {ONCE_FLAG_INIT, NULL};
    return &slot;
}

static void init_instance(void) {
    keyboard_probe_slot()->value = mano_keyboard_probe_create();
}

mano_keyboard_probe_t *mano_keyboard_probe_instance(void) {
    mano_keyboard_probe_slot_t *slot = keyboard_probe_slot();
    call_once(&slot->once, init_instance);
    return slot->value;
}

int mano_keyboard_probe_height(mano_keyboard_probe_t *probe) {
    if (probe == NULL) {
        return 0;
    }

#ifdef SDL_PLATFORM_ANDROID
    (void)mtx_lock(&probe->mutex);
    const uint64_t now = SDL_GetTicksNS();

    if (probe->last_query_ns != 0U &&
        now - probe->last_query_ns < QUERY_INTERVAL_NS) {
        const int cached = probe->cached_height;
        (void)mtx_unlock(&probe->mutex);
        return cached;
    }

    probe->last_query_ns = now;
    probe->cached_height = android_keyboard_height();

    const int height = probe->cached_height;
    (void)mtx_unlock(&probe->mutex);
    return height;
#else
    return probe->cached_height;
#endif
}
