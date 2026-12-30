#ifndef MANO_ENGINE_UI_FONT_SET_TYPES_H
#define MANO_ENGINE_UI_FONT_SET_TYPES_H

#include <stddef.h>
#include <stdint.h>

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

#endif // MANO_ENGINE_UI_FONT_SET_TYPES_H
