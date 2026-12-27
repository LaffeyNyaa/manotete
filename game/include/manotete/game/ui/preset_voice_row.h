#ifndef MANOTETE_GAME_UI_PRESET_VOICE_ROW_H
#define MANOTETE_GAME_UI_PRESET_VOICE_ROW_H

#include <cstddef>
#include <string>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;

/// The recorded-voice row of the preset detail pane: the share its label takes,
/// the three buttons and the file name they share the row with, and the key
/// that ties a running preview to the preset it belongs to.
struct preset_voice_row {
    /// The four controls of the voice row plus the block height they need: the
    /// three buttons keep their measured widths right-aligned and the file name
    /// takes the rest, dropping the buttons to a second row when one is narrow.
    struct preset_voice_boxes {
        engine::ui::rect play;
        engine::ui::rect import;
        engine::ui::rect remove;
        engine::ui::rect display;
        float block_height = 0.0F;
    };

    /// The share the detail rows give their label, measured from the widest of
    /// their labels so the name and voice controls line up while the voice row
    /// still leaves room for its buttons.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param pane Sub-pane rectangle whose rows are drawn.
    /// @return Computed value in the units of the surrounding layout.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static float label_share(frame &frame, const rect &pane);

    /// Measures the row from the button labels the current language provides.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param control Inner content rectangle, excluding panel padding.
    /// @param voice_top Top edge of the voice row.
    /// @return The four control rectangles and the height the row needs.
    /// @throws std::bad_alloc when measuring text or allocating state.
    static preset_voice_boxes measure_boxes(frame &frame, const rect &control,
                                            float voice_top);

    /// Draws the stored file name, or the placeholder while no voice is set.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param display_box Rectangle the widget occupies in logical pixels.
    /// @param voice Stored path of the voice inside the character folder.
    /// @param alpha Clamped alpha in 0 to 1.
    static void draw_display(frame &frame, const rect &display_box,
                             std::string_view voice, float alpha);

    /// Draws the preview, import and remove buttons of the row; the preview
    /// button reports the preset it belongs to so stopping it targets the same
    /// item.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param boxes Read-only preset_voice_boxes borrowed for the call.
    /// @param identity Read-only std::string borrowed for the call.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param ready True when the action is enabled and acknowledged.
    static void draw_buttons(core::game &game, frame &frame, data::preset &item,
                             const preset_voice_boxes &boxes,
                             const std::string &identity, float alpha,
                             bool ready);

    /// The item a running voice preview belongs to, so selecting another preset
    /// stops the preview even when two presets share a voice file.
    /// @param entry Single element of the caller's collection, read only.
    /// @param index Zero-based index into the surrounding list.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::string preview_key(const data::character &entry,
                                   std::size_t index);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PRESET_VOICE_ROW_H
