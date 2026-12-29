#ifndef MANO_ENGINE_UI_FONT_SET_H
#define MANO_ENGINE_UI_FONT_SET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

/// One font file read from the device, kept in memory so FreeType can open a
/// face on it directly and never has to go back to the file. `bytes` is
/// `malloc`ed and owned by the blob.
typedef struct mano_font_blob {
    uint8_t *bytes;
    size_t size;
} mano_font_blob_t;

/// The files the interface draws with; roles that name the same file share one
/// blob, and a role the device has no font for stays NULL. The three pointers
/// reference blobs the set owns, so a shared blob is released once.
typedef struct mano_font_set {
    mano_font_blob_t *body;
    mano_font_blob_t *title;
    mano_font_blob_t *fallback;
} mano_font_set_t;

/// Zeroes the set so a stack-allocated one can be passed straight in.
void mano_font_set_init(mano_font_set_t *fonts);

/// Releases every distinct blob and zeroes the set; NULL is a no-op.
void mano_font_set_release(mano_font_set_t *fonts);

/// @return True when the set holds at least one blob.
bool mano_font_set_empty(const mano_font_set_t *fonts);

/// Finds the three font files and reads each of them once, sharing one blob
/// between roles that name the same file.
/// @param out Receives the set; released with `mano_font_set_release`.
/// @return OK even when no font was found, ERR_ALLOC when a blob or a path
/// cannot be allocated, or ERR_INVALID for a NULL `out`.
mano_status_t mano_load_font_set(mano_font_set_t *out);

#endif // MANO_ENGINE_UI_FONT_SET_H
