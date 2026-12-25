#ifndef MANOTETE_GAME_ITEM_ITEM_IMAGE_H
#define MANOTETE_GAME_ITEM_ITEM_IMAGE_H

#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::game::item {
/// Prepares an item image for upload: decodes any common image format, shrinks
/// it within `item_image_limit` and writes a WebP into `output_path`.
/// @throws std::bad_alloc when resizing or encoding allocates.
/// @return False when the source cannot be decoded or the output cannot be
/// written within the size limit.
[[nodiscard]] bool prepare_image(std::string_view source_path,
                                 const std::string &output_path);
} // namespace manotete::game::item

#endif // MANOTETE_GAME_ITEM_ITEM_IMAGE_H
