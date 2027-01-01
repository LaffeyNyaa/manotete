#ifndef MANO_GAME_ITEM_ITEM_IMAGE_H
#define MANO_GAME_ITEM_ITEM_IMAGE_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// Prepares an item image for upload: keeps a WebP already within
/// `MANO_ITEM_IMAGE_LIMIT` byte for byte, otherwise decodes any common
/// image format, shrinks it within the limit and writes a WebP at quality 85
/// into `output_path`.
/// @param source_path Borrowed source image path; caller keeps ownership.
/// @param source_size Byte count of `source_path`.
/// @param output_path Borrowed destination path; caller keeps ownership.
/// @param output_size Byte count of `output_path`.
/// @return `MANO_OK` when `output_path` holds a WebP within the size limit,
/// otherwise the error behind the undecodable source or the output that cannot
/// be written within the limit.
mano_status_t mano_item_prepare_image(const char *source_path,
                                      size_t source_size,
                                      const char *output_path,
                                      size_t output_size);

#endif // MANO_GAME_ITEM_ITEM_IMAGE_H
