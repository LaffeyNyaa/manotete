#ifndef MANOTETE_GAME_UI_SCENE_EDIT_PAGE_H
#define MANOTETE_GAME_UI_SCENE_EDIT_PAGE_H

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_edit_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The scene editor's field column: the rows that edit the name, position,
/// facing, image, music and reverb of one scene together with the commits that
/// write them, the preview that shows the picked art, and the escape order and
/// scene switch that reset the shared view state.
struct scene_edit_page {
    /// Copies the stored scene into the text buffers that back the fields.
    /// @param view View state read and updated for this frame.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void sync_fields(scene_state &view, const data::scene &item);

    /// Commits one position axis once the field settles, rounded back into the
    /// buffer so the shown text matches the stored value.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param axis Count or index used by axis.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void apply_position(core::game &game, data::map &map_data,
                               data::scene &item, std::size_t axis,
                               std::string_view text);

    /// Commits the facing field, which stores radians so the degrees shown in
    /// the buffer never drift by a wrap.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void apply_yaw(core::game &game, data::map &map_data,
                          data::scene &item, std::string_view text);

    /// The labels the open music panel draws; a panel can stay open for many
    /// frames, so they are shared with the popup and rebuilt only when the
    /// track list or the language behind them changes.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::shared_ptr<const std::vector<std::string>>
    cached_music_labels(scene_state &view, const data::map &map_data);

    /// The scene's own picture, which fades in once the art is in VRAM.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_preview(core::game &game, frame &frame, scene_state &view,
                             const rect &box, const data::scene &item);

    /// The music dropdown, which stores the picked track's id rather than its
    /// index so a reordered playlist keeps the same track selected.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param area Screen rectangle in logical pixels.
    /// @param top Top edge in logical pixels.
    /// @param covered Borrowed panel_block supplied by the caller.
    static void draw_music_row(core::game &game, frame &frame,
                               scene_state &view, data::map &map_data,
                               data::scene &item, const rect &area, float top,
                               panel_block &covered);

    /// The indoor echo switch, which stays hidden unless the scene echoes.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param area Screen rectangle in logical pixels.
    /// @param top Top edge in logical pixels.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void draw_echo_row(core::game &game, frame &frame,
                              data::map &map_data, data::scene &item,
                              const rect &area, float top);

    /// The name field, which commits on submit or focus loss so a rejected
    /// rename snaps back to the stored name.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param area Screen rectangle in logical pixels.
    /// @param top Top edge in logical pixels.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_name_row(core::game &game, frame &frame, scene_state &view,
                              data::scene &item, data::map &map_data,
                              const rect &area, float top);

    /// The preview box, its upload and import buttons and the caption row.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param area Screen rectangle in logical pixels.
    /// @param layout The measured panel boxes of this frame.
    /// @param origin Top edge of the scrolling content in logical pixels.
    /// @param rows The measured row offsets of this frame.
    /// @param content_w Width of the scrolling content in logical pixels.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_image_section(core::game &game, frame &frame,
                                   scene_state &view, const data::scene &item,
                                   const rect &area,
                                   const scene_edit_layout::panel_boxes &layout,
                                   float origin,
                                   const scene_edit_layout::form_rows &rows,
                                   float content_w);

    /// The three position axes and the facing field, with the hint that shows
    /// while any of them holds an unparsable value.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param area Screen rectangle in logical pixels.
    /// @param origin Top edge of the scrolling content in logical pixels.
    /// @param rows The measured row offsets of this frame.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_position_rows(core::game &game, frame &frame,
                                   scene_state &view, data::scene &item,
                                   data::map &map_data, const rect &area,
                                   float origin,
                                   const scene_edit_layout::form_rows &rows);

    /// Reset the preview state when the editor moved to another scene,
    /// returning the scroll region to its top so the next scene opens at its
    /// name field rather than wherever the previous scene left the offset.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param editor Editor state owning the current selection.
    /// @param item Single element of the caller's collection, borrowed for the
    /// call.
    static void sync_scene_switch(core::game &game, frame &frame,
                                  scene_state &view,
                                  const core::map_editor_state &editor,
                                  data::scene &item);

    /// Escape closes the dialog first, then focus, then menus, then the screen.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param view View state read and updated for this frame.
    /// @param blocking True to enable blocking; false to leave it off.
    static void handle_scene_escape(core::game &game, frame &frame,
                                    core::map_editor_state &editor,
                                    scene_state &view, bool blocking);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCENE_EDIT_PAGE_H
