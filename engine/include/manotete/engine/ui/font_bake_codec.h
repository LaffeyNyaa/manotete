#ifndef MANO_ENGINE_UI_FONT_BAKE_CODEC_H
#define MANO_ENGINE_UI_FONT_BAKE_CODEC_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_rasterizer_types.h"

/// Everything that changes baked glyph output folded into one value: the font
/// file contents, the game version, the FreeType version and the bake
/// parameters. A mismatch names a different cache file, so an update retires
/// old entries instead of reading stale ones.
/// @param fonts The font set the glyphs are baked from.
/// @param version NUL-terminated game version string.
/// @return The fingerprint naming this bake's cache file.
uint64_t mano_font_bake_fingerprint(const mano_font_set_t *fonts,
                                    const char *version);

/// Encodes the whole baked glyph table for one fingerprint, byte-deterministic
/// for the same entries.
/// @param fingerprint The value the file's header carries.
/// @param entries Baked glyphs to store, texels included.
/// @return OK and the owned file bytes, which the caller frees; ERR_INVALID for
/// a NULL argument, ERR_RANGE when the table exceeds the format guard rails, or
/// ERR_ALLOC.
mano_bytes_result_t
mano_font_bake_encode(uint64_t fingerprint,
                      const mano_baked_glyph_table_t *entries);

/// Decodes the entries a file holds.
/// @param fingerprint The value the file's header must carry.
/// @param data The whole file as read from disk.
/// @param size Byte length of `data`.
/// @param out Receives the decoded glyphs; released with
/// `mano_baked_glyph_table_release`. Left untouched on failure.
/// @return OK, ERR_INVALID for a NULL argument, ERR_PARSE for a corrupt,
/// truncated or mismatched file, or ERR_ALLOC.
mano_status_t mano_font_bake_decode(uint64_t fingerprint, const uint8_t *data,
                                    size_t size, mano_baked_glyph_table_t *out);

#endif // MANO_ENGINE_UI_FONT_BAKE_CODEC_H
