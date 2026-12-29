#include "manotete/engine/video/codec_input_layout.h"

#if defined(__ANDROID__)

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL_loadso.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include "manotete/engine/video/codec_input_layout_types.h"

// The NDK media entry points live in one shared object that every supported
// system already links, so opening it by name is a refcount bump rather than a
// real load.
static const char CODEC_LIBRARY[] = "libmediandk.so";

// A resolved symbol reaches this file as `SDL_FunctionPointer`; the cast back
// to the signature the call site needs is the only spelling C17 offers.
typedef AMediaFormat *(*input_format_query)(AMediaCodec *codec);

// Android 28 introduced the input-format query. A direct call would make the
// loader reject this library on the older systems the game's minimum supports,
// so the symbol resolves at run time and a miss leaves the plain frame layout.
static AMediaFormat *query_input_format(AMediaCodec *codec) {
    if (codec == NULL) {
        return NULL;
    }

    SDL_SharedObject *const library = SDL_LoadObject(CODEC_LIBRARY);

    if (library == NULL) {
        return NULL;
    }

    const input_format_query get_input_format =
        (input_format_query)SDL_LoadFunction(library,
                                             "AMediaCodec_getInputFormat");

    // The returned format is a fresh object the caller deletes, not a pointer
    // into the shared object, so it stays valid after the handle is released.
    AMediaFormat *format = NULL;

    if (get_input_format != NULL) {
        format = get_input_format(codec);
    }

    (void)SDL_UnloadObject(library);
    return format;
}

// Android 28 also introduced the slice-height key. It is a pointer variable in
// the shared object, so the lookup reads the text it holds while the handle is
// open and closes the handle before returning; the caller only compares that
// text during its own call.
static bool query_slice_height(AMediaFormat *format, int32_t *slice_height) {
    SDL_SharedObject *const library = SDL_LoadObject(CODEC_LIBRARY);

    if (library == NULL) {
        return false;
    }

    const char *const *const key_slot = (const char *const *)SDL_LoadFunction(
        library, "AMEDIAFORMAT_KEY_SLICE_HEIGHT");

    const bool found = key_slot != NULL && *key_slot != NULL &&
                       AMediaFormat_getInt32(format, *key_slot, slice_height);

    (void)SDL_UnloadObject(library);
    return found;
}

mano_codec_input_layout_t
mano_codec_input_layout_query(AMediaCodec *codec,
                              mano_codec_frame_size_t frame) {
    const int width = frame.width;
    const int height = frame.height;

    mano_codec_input_layout_t layout = {width, height};

    // Both queries resolve at run time, so the plain frame layout stands when
    // either is absent.
    AMediaFormat *format = query_input_format(codec);

    if (format == NULL) {
        return layout;
    }

    int32_t stride = 0;
    int32_t slice_height = 0;

    if (AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_STRIDE, &stride) &&
        stride >= width && (stride % 2) == 0) {
        layout.stride = (int)stride;
    }

    if (query_slice_height(format, &slice_height) && slice_height >= height &&
        (slice_height % 2) == 0) {
        layout.slice_height = (int)slice_height;
    }

    (void)AMediaFormat_delete(format);
    return layout;
}

#else

// MediaCodec only exists on Android; the declaration keeps this translation
// unit non-empty elsewhere.
extern int mano_codec_input_layout_stub;

#endif
