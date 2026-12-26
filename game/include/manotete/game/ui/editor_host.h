#ifndef MANOTETE_GAME_UI_EDITOR_HOST_H
#define MANOTETE_GAME_UI_EDITOR_HOST_H

#include <deque>
#include <memory>
#include <vector>

#include "manotete/game/core/game.h"
#include "manotete/game/ui/character_edit_expressions.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/character_edit_presets.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/editor_host_types.h"
#include "manotete/game/ui/map_edit_actions.h"
#include "manotete/game/ui/map_edit_canvas.h"
#include "manotete/game/ui/map_edit_meta.h"
#include "manotete/game/ui/scene_edit_adjacent.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/stage_sprite_layout.h"

namespace manotete::game::ui {
/// UI behaviour for this screen domain, driven through its game owner.
class editor_host {
  public:
    explicit editor_host(core::game &owner);

    ~editor_host();
    editor_host(const editor_host &) = delete;
    editor_host &operator=(const editor_host &) = delete;
    editor_host(editor_host &&) = delete;
    editor_host &operator=(editor_host &&) = delete;

    [[nodiscard]] core::game &owner() const;

    /// Clears the add-adjacent dialog and closes its dropdown.
    void close_adjacent_dialog(scene_state &view) const;

    /// Restores the preset list from the snapshot taken when the modal opened
    /// and deletes the voice files imported while it was open.
    void close_presets_modal() const;

    /// Closes the term modal and discards the edits made since it opened.
    void close_terms_modal() const;

    /// Closes the tone dialog and restores the sample and Fish reference from
    /// its open snapshot.
    void close_tone_modal() const;

    /// Commits the modal's draft list: validates it, drops the voice files
    /// nothing references any more and saves the character.
    void confirm_presets_modal() const;

    /// Closes the term modal and stores the edited character.
    void confirm_terms_modal() const;

    /// Commits the tone dialog and stores the character.
    void confirm_tone_modal() const;

    /// Draws the add-adjacent dialog while its fade is visible.
    void draw_adjacent_modal(frame &frame, scene_state &view) const;

    /// Draws the adjacent scene list with its drag reorder and delete rows and
    /// the add button; `top` is the top of its section title.
    void draw_adjacent_panel(frame &frame, scene_state &view,
                             data::map &map_data, data::scene &item,
                             const rect &area, float top) const;

    void draw_canvas_body(frame &frame, map_state &view, data::map &map_data,
                          const map_layout &layout, const canvas_camera &camera,
                          bool assets_ready, std::optional<std::size_t> hovered,
                          bool card_pressed) const;

    void draw_character_edit() const;

    /// Draws the red, green and blue channel inputs of the theme color row and
    /// saves the character when one changes.
    void draw_color_channels(frame &frame, character_state &view,
                             data::character &entry, const rect &control,
                             float top) const;

    void draw_context_menu(frame &frame, core::map_editor_state &editor,
                           map_state &view, data::map &map_data,
                           const map_layout &layout) const;

    /// Draws the inline edit message below the expression cards.
    void draw_edit_message(frame &frame, const rect &content,
                           const edit_metrics &metrics) const;

    void draw_expression_modal(frame &frame, float opacity,
                               bool interactive) const;

    void draw_expressions(frame &frame, character_state &view,
                          data::character &entry, const rect &content,
                          const edit_metrics &metrics, bool assets_ready) const;

    void draw_fields(frame &frame, character_state &view,
                     data::character &entry, const rect &content,
                     const edit_metrics &metrics, panel_block &panel) const;

    void draw_map_edit() const;

    void draw_map_music_modal(frame &frame, map_state &view) const;

    /// Draws the map metadata column: its name, thumbnail, music, spawn point
    /// and background prose, all scrolling inside the column.
    void draw_meta(frame &frame, map_state &view,
                   core::map_editor_state &editor, const map_layout &layout,
                   data::map &map_data, bool assets_ready) const;

    void draw_modals(frame &frame, map_state &view) const;

    /// Lays out the right detail pane of the preset the list selected,
    /// including its recorded-voice preview button.
    void draw_preset_detail(frame &frame, data::character &entry,
                            character_state &view, const rect &pane,
                            float body_bottom, bool ready, float alpha) const;

    /// Lays out the left preset-name column inside its framed panel and reports
    /// the pressed row, or null.
    std::optional<std::size_t>
    draw_preset_names(frame &frame, data::character &entry,
                      character_state &view, const rect &content,
                      float body_bottom, bool ready, float alpha) const;

    void draw_presets_field(frame &frame, const rect &content,
                            const edit_metrics &metrics) const;

    /// Draws the modal that edits the character's presets, their speech and
    /// optional recorded voices.
    void draw_presets_modal(frame &frame, float opacity,
                            bool interactive) const;

    void draw_scene_edit() const;

    void draw_terms_modal(frame &frame, float opacity, bool interactive) const;

    /// Draws the button that opens the voice configuration dialog.
    void draw_tone_field(frame &frame, const rect &content,
                         const edit_metrics &metrics) const;

    /// Draws the voice configuration dialog holding the sound sample and the
    /// Fish Audio voice id.
    void draw_tone_modal(frame &frame, float opacity, bool interactive) const;

    /// Opens the tone dialog and captures the rollback snapshot.
    void open_tone_modal() const;

    /// The same resolution for a stored asset path, which joins the user
    /// directory before it reaches the cache.
    bool resolve_editor_stage_image(std::string_view path,
                                    stage_image &image) const;

    /// Resolves the image at `path` into `image`, asking the GPU for its size
    /// only when the texture changed; reports whether the image can be drawn.
    /// `path` is already a cache key.
    bool resolve_stage_image(std::string_view path, stage_image &image) const;

    /// Reports a preset problem in the modal's message line, which outlives the
    /// frame it is written in.
    void set_presets_message(std::string_view key) const;

    /// Stops the preview this screen started and hands the audible music back
    /// to the owner that had it, instead of silencing it.
    void stop_music_preview() const;

    /// Fills the view buffers from the character the editor opened.
    void sync_character(character_state &view,
                        const data::character &entry) const;

    /// Fills the metadata panel edit buffers and restores the floor the view
    /// shows.
    void sync_meta(map_state &view, core::map_editor_state &editor,
                   data::map &map_data) const;

    /// Stops the preview once the modal stops being interactive or the list
    /// moved the selection to another preset.
    void sync_preset_preview(data::character &entry, character_state &view,
                             bool ready) const;

    void update_dialogs(frame &frame, character_state &view) const;

  private:
    static void prepare_character_edit(core::game &game,
                                       engine::ui::frame &frame,
                                       character_state &view,
                                       core::character_editor_state &editor,
                                       data::character &entry);

    static void draw_character_edit_fields(core::game &game,
                                           engine::ui::frame &frame,
                                           character_state &view,
                                           data::character &entry);

    static void draw_character_edit_modals(core::game &game,
                                           engine::ui::frame &frame,
                                           character_state &view,
                                           core::character_editor_state &editor,
                                           bool overlay);

    static void prepare_scene_edit(core::game &game, engine::ui::frame &frame,
                                   scene_state &view,
                                   core::map_editor_state &editor,
                                   bool &blocking);

    static void handle_scene_edit_navigation(core::game &game,
                                             engine::ui::frame &frame,
                                             scene_state &view,
                                             core::map_editor_state &editor,
                                             bool blocking);

    static void draw_scene_edit_fields(core::game &game,
                                       engine::ui::frame &frame,
                                       scene_state &view, data::map &map_data,
                                       data::scene &item,
                                       const scene_field_geometry &geometry);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_EDITOR_HOST_H
