#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_FIELDS_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_FIELDS_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;

/// The four bound fields of the character editor page, from the name and its
/// theme colour down to the speech language and the terms button.
struct character_edit_fields {
    /// How many gender choices the dropdown offers.
    /// @return The number of stored gender keys.
    static std::size_t gender_option_count();

    /// Commits the name field once it loses focus or its edit is submitted; the
    /// rename moves the folder and follows into every reference, or changes
    /// nothing, puts the stored name back and reports why in the error dialog.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view View state read and updated for this frame.
    /// @param entry Single element of the caller's collection, read only.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void commit_character_name(core::game &game, character_state &view,
                                      data::character &entry);

    /// Draws the text of an input in a custom tint, since fields have one
    /// color.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @param tint Borrowed color supplied by the caller.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void tint_input_text(frame &frame, widget_id id, const rect &box,
                                std::string_view text, color tint);

    /// The gender and TTS dropdown labels, rebuilt only when the language
    /// changes; the dropdown panel asks for them every frame it stays open.
    /// @param view View state read and updated for this frame.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void sync_option_labels(character_state &view);

    /// Draws the four field labels of the page.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param name_row Row boxes of the name field.
    /// @param color_row Row boxes of the theme colour row.
    /// @param gender_row Row boxes of the gender dropdown.
    /// @param tts_row Row boxes of the speech language row.
    static void draw_labels(frame &frame, const row_boxes &name_row,
                            const row_boxes &color_row,
                            const row_boxes &gender_row,
                            const row_boxes &tts_row);

    /// Draws the name field, tinted with the theme colour, and the channel
    /// inputs that edit it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param entry Single element of the caller's collection, read only.
    /// @param name_row Row boxes of the name field.
    /// @param color_row Row boxes of the theme colour row.
    /// @param metrics Read-only edit_metrics borrowed for the call.
    static void draw_name_and_color(core::game &game, frame &frame,
                                    character_state &view,
                                    data::character &entry,
                                    const row_boxes &name_row,
                                    const row_boxes &color_row,
                                    const edit_metrics &metrics);

    /// Draws the gender dropdown and stores the choice it reports.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param entry Single element of the caller's collection, read only.
    /// @param gender_row Row boxes of the gender dropdown.
    /// @param panel Borrowed panel_block supplied by the caller.
    static void draw_gender_dropdown(core::game &game, frame &frame,
                                     character_state &view,
                                     data::character &entry,
                                     const row_boxes &gender_row,
                                     panel_block &panel);

    /// Draws the speech language dropdown and the button that opens the terms
    /// modal.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param entry Single element of the caller's collection, read only.
    /// @param tts_row Row boxes of the speech language row.
    /// @param metrics Read-only edit_metrics borrowed for the call.
    /// @param panel Borrowed panel_block supplied by the caller.
    static void
    draw_tts_and_terms(core::game &game, frame &frame, character_state &view,
                       data::character &entry, const row_boxes &tts_row,
                       const edit_metrics &metrics, panel_block &panel);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_FIELDS_H
