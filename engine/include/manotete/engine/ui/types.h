#ifndef MANO_ENGINE_UI_TYPES_H
#define MANO_ENGINE_UI_TYPES_H

#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/ui_types.h"

/// The style the toolkit's rows share: size and tint are the usual decisions,
/// and the line box follows the font size unless the caller overrides it.
/// @param size Font size in dp.
/// @param tint Text color.
/// @param align Alignment inside the box.
/// @param line_height Line box height in dp, or zero to derive it.
/// @param face Body or title face.
/// @return The filled style; wrap, ellipsis and centering stay off.
mano_text_style_t mano_make_text_style(int size, mano_color_t tint,
                                       mano_text_align_t align,
                                       float line_height,
                                       mano_font_face_t face);

/// @param value Radius in dp of every corner.
/// @return Corners rounded the same on all four sides.
mano_corners_t mano_uniform_corners(float value);

/// Hashes a stable widget name, such as "settings-tab-video".
/// @param name Widget name.
/// @param size Byte length of `name`.
/// @return The id the widget's state is kept under.
mano_widget_id_t mano_widget_key(const char *name, size_t size);

/// Hashes a stable widget name for one numbered slot of an owner.
/// @param name Widget name shared by the slots.
/// @param size Byte length of `name`.
/// @param index Slot number inside that owner.
/// @return The id the slot's state is kept under.
mano_widget_id_t mano_widget_key_index(const char *name, size_t size,
                                       size_t index);

/// Builds a stable widget name from a prefix and a text suffix, such as a row's
/// script name, so the widget state follows the entry instead of its position
/// in the list.
/// @param key Prefix and suffix halves of the name.
/// @return The id the row's state is kept under.
mano_widget_id_t mano_widget_key_suffix(mano_widget_suffix_t key);

#endif // MANO_ENGINE_UI_TYPES_H
