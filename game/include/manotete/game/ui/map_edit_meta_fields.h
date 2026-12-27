#ifndef MANOTETE_GAME_UI_MAP_EDIT_META_FIELDS_H
#define MANOTETE_GAME_UI_MAP_EDIT_META_FIELDS_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;

/// The metadata column of the map editor: the bound name and background fields
/// with the commits that write them, and the thumbnail, music and spawn blocks
/// stacked under them.
struct map_edit_meta_fields {
    /// The heights the metadata column lays its rows out from, all measured
    /// from the fonts the current bake provides.
    struct meta_heights {
        float background_box_height;
        float background_top;
        float content_height;
        float message_top;
        float message_height;
    };

    /// Commits the name field once it loses focus or its edit is submitted; the
    /// rename moves the folder and follows into every reference, or changes
    /// nothing, puts the stored name back and reports why in the error dialog.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void commit_map_name(core::game &game, map_state &view,
                                data::map &map_data);

    /// Commits the background field once it loses focus; the text is free-form,
    /// so it stores verbatim and rewrites the map's JSON without the rename
    /// cascade.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void commit_map_background(core::game &game, map_state &view,
                                      data::map &map_data);

    /// Measures the column from the fonts the current bake provides.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param message Borrowed UTF-8 text; must outlive the call.
    /// @param area Screen rectangle in logical pixels.
    /// @param muted_height Scalar value in muted height, in the units of the
    /// surrounding layout.
    /// @return The measured block heights and the column content height.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static meta_heights measure_meta(frame &frame, const data::map &map_data,
                                     std::string_view message, const rect &area,
                                     float muted_height);

    /// The name field, which commits on submit or focus loss so a rejected
    /// rename snaps back to the stored name.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param area Screen rectangle in logical pixels.
    /// @param top Top edge in logical pixels.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_name_field(core::game &game, frame &frame, map_state &view,
                                data::map &map_data, const rect &area,
                                float top);

    /// The thumbnail label, its upload button and the picture box, which holds
    /// a loading label until the art is in VRAM.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param area Screen rectangle in logical pixels.
    /// @param top Top edge in logical pixels.
    /// @param assets_ready True to enable assets ready; false to leave it off.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_thumb_block(core::game &game, frame &frame,
                                 map_state &view, data::map &map_data,
                                 const rect &area, float top,
                                 bool assets_ready);

    /// The music row: its caption and the button that opens the music modal.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param editor Editor state owning the current selection.
    /// @param area Screen rectangle in logical pixels.
    /// @param top Top edge in logical pixels.
    static void draw_music_block(frame &frame, core::map_editor_state &editor,
                                 const rect &area, float top);

    /// The spawn point dropdown, or the hint that a map without scenes has
    /// nothing to spawn on.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param covered Borrowed panel_block supplied by the caller.
    /// @param area Screen rectangle in logical pixels.
    /// @param top Top edge in logical pixels.
    /// @param muted_height Scalar value in muted height, in the units of the
    /// surrounding layout.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void draw_spawn_block(core::game &game, frame &frame,
                                 map_state &view, data::map &map_data,
                                 panel_block &covered, const rect &area,
                                 float top, float muted_height);

    /// The background prose. The buffer is the field's to lose: it refills only
    /// when the stored text changed underneath, and it commits on focus loss
    /// like the name field, so typing never rewrites the map's JSON every
    /// frame.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param area Screen rectangle in logical pixels.
    /// @param top Top edge in logical pixels.
    /// @param background_top Scalar value in background top, in the units of
    /// the surrounding layout.
    /// @param box_height Scalar value in box height, in the units of the
    /// surrounding layout.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void draw_background_block(core::game &game, frame &frame,
                                      map_state &view, data::map &map_data,
                                      const rect &area, float top,
                                      float background_top, float box_height);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_META_FIELDS_H
