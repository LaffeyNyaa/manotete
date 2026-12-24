#ifndef MANOTETE_GAME_UI_SCRIPT_EDITOR_HOST_H
#define MANOTETE_GAME_UI_SCRIPT_EDITOR_HOST_H

#include <deque>
#include <memory>
#include <vector>

#include "manotete/game/core/game.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/script_cast.h"
#include "manotete/game/ui/script_edit_dialogue.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"
#include "manotete/game/ui/script_edit_stage.h"
#include "manotete/game/ui/script_edit_stage_draw.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/script_list_modals.h"
#include "manotete/game/ui/script_modal.h"

namespace manotete::game::ui {
/// UI behaviour for this screen domain, driven through its game owner.
class script_editor_host {
  public:
    explicit script_editor_host(core::game &owner);

    ~script_editor_host();
    script_editor_host(const script_editor_host &) = delete;
    script_editor_host &operator=(const script_editor_host &) = delete;
    script_editor_host(script_editor_host &&) = delete;
    script_editor_host &operator=(script_editor_host &&) = delete;

    [[nodiscard]] core::game &owner() const;

    /// Moves the preview to its next line, ending it after the last one.
    void advance_script_preview() const;

    /// Points one actor slot at the option at `index` of its dropdown.
    void apply_actor_change(const script_edit::speaker_field &target,
                            int index) const;

    /// Starts the stage preview; the mask holds black until its images are in
    /// VRAM, then reveals the stage and the typing line.
    void begin_script_preview(bool scene_only) const;

    /// The map the script binds to, or null when it has none or it is missing.
    [[nodiscard]] const data::map *bound_map() const;

    /// The character with `id`, or null when the project has none.
    [[nodiscard]] const data::character *
    character_by_id(std::string_view id) const;

    /// The cast a script edit offers, snapshot entries first and library-only
    /// ones after, deduplicated by id, so a device without the character still
    /// lists the captured one and a locally re-created one never appears twice.
    [[nodiscard]] std::vector<script_cast::character_choice>
    character_choices() const;

    /// The script the editor is showing, or null when it vanished.
    [[nodiscard]] data::script_document *current_script() const;

    /// Draws the speaking-character cards below the props block; `y` is the
    /// column cursor, which the cards advance. `view` is the scroll region
    /// clipping them, so a card's dropdown closes once its control scrolls out
    /// of sight.
    void draw_actors(frame &frame, const rect &view, script_state &state,
                     float alpha, const rect &content, float &y) const;

    void draw_add_actor(frame &frame, script_state &state, float alpha,
                        const script_edit::add_actor_place &place) const;

    void draw_bars(frame &frame, script_state &state, float alpha) const;

    /// Draws the add dialog; `interactive` stays false until it finished fading
    /// in, so no input reaches it before or during the fade.
    void draw_create(frame &frame, script_state &state, float opacity,
                     bool interactive) const;

    void draw_delete(frame &frame, script_state &state, bool interactive) const;

    void draw_left_column(frame &frame, script_state &state, float alpha) const;

    void draw_rename(frame &frame, script_state &state, float opacity,
                     bool interactive) const;

    /// The scene and dialogue delete confirmation, shared by the list and the
    /// editor so both keep the same fade, Escape and clamping behavior.
    void draw_script_delete(engine::ui::frame &frame, bool interactive) const;

    /// A null `typer` shows the whole text, as the idle editor needs.
    void draw_script_dialogue(engine::ui::frame &frame,
                              const data::script_line *line,
                              const typewriter *typer) const;

    void draw_script_edit() const;

    /// Draws the chrome around the stage, fading it in and out with the
    /// pointer.
    void draw_script_edit_panels() const;

    void draw_script_edit_stage() const;

    void draw_script_list() const;

    /// The editor's result message dialog, shared by both screens because an
    /// export started on the list lands back on either one.
    void draw_script_message(engine::ui::frame &frame, bool interactive) const;

    void draw_script_preview_black() const;

    /// Draws the scene image of `path`, asking the GPU for its size again only
    /// when the image changes. A null or empty path clears the cached image.
    void draw_stage_background(engine::ui::frame &frame, script_state &state,
                               const std::string *path) const;

    /// Draws the sprites the shown line asks for and animates them like the
    /// played stage; a null line fades every sprite out.
    void draw_stage_sprites(engine::ui::frame &frame, script_state &state,
                            const data::script_line *line, float opacity) const;

    void draw_top_bar(frame &frame, script_state &state, float alpha) const;

    /// Draws the audition button and the voice status line under the voice
    /// buttons, reporting a press through the preview channel.
    void draw_voice_actions(engine::ui::frame &frame, script_state &state,
                            float alpha, const engine::ui::rect &content,
                            float top, data::script_line *line) const;

    /// Begins the closing mask; the preview resets itself once the mask
    /// revealed the editor again.
    void end_script_preview() const;

    /// Opens one script from the list, or a new one when the index is out of
    /// range.
    void enter_edit(std::size_t index) const;

    /// Leaves the main menu for the script list.
    void enter_list() const;

    /// Handles Esc inside the script screens; returns true when consumed.
    [[nodiscard]] bool escape() const;

    /// The expression names one character offers, the resolved (snapshot-first)
    /// document's list first and the library-only ones after, deduplicated by
    /// name, so a deleted expression stays selectable from the snapshot and a
    /// new local one joins it. Every dropdown and its change handler read this
    /// one list, so their index maps can never drift apart.
    [[nodiscard]] std::vector<std::string>
    expression_choices(std::string_view character_id) const;

    /// Shows the saved readout without touching the disk.
    void mark_script_saved() const;

    /// Opens the delete confirmation for the selected scene (0) or line (1).
    void open_script_delete(int target) const;

    /// Plays a line's track, reusing the running playback when the track is the
    /// same; also used when the editor's music selection changes.
    void play_line_music(script_state &state, const data::map *map,
                         const data::script_line *line) const;

    /// Requests the paths in the background, so a later `ready` finds them
    /// decoding instead of starting them then.
    void prefetch(const std::vector<std::string> &paths) const;

    /// Whether a preview would have at least one line to play, so the editor
    /// disables its buttons instead of a silent no-op.
    [[nodiscard]] bool preview_available(bool scene_only) const;

    /// Requests the paths and reports whether every one is in VRAM or has
    /// stopped retrying, so a screen can hold black until its images are ready.
    [[nodiscard]] bool ready(const std::vector<std::string> &paths) const;

    void request_rename(script_state &state) const;

    /// Starts decoding a script voice file on a worker and returns its token;
    /// the caller may update the line, audition or drop the result by token.
    std::uint64_t
    request_voice_preview(script_state &state, const std::string &relative,
                          const script_edit::voice_scene &scene) const;

    /// Returns both side columns to the top of their content. Navigation lands
    /// on a dialogue whose content is shorter than what the previous one
    /// scrolled to, so a kept offset would leave the new line's fields above
    /// the visible band.
    void reset_column_scroll() const;

    void run_line_op(script_edit::edit_op op) const;

    /// Runs a scene or line operation on the selected one.
    void run_scene_op(script_edit::edit_op op) const;

    /// Writes the script back to disk and shows the saved readout.
    void save_script() const;

    /// Resolves the preview scene of one script scene, or a dry context when
    /// the scene is not bound to a map scene.
    [[nodiscard]] script_edit::voice_scene
    scene_of(std::size_t scene_index) const;

    /// The cache keys of the background and sprites one scene of the open
    /// script shows, so a screen can load that scene before revealing it.
    [[nodiscard]] std::vector<std::string> scene_paths(std::size_t scene) const;

    /// The cache keys of every background and sprite the open script shows.
    [[nodiscard]] std::vector<std::string> script_paths() const;

    [[nodiscard]] data::script_line *selected_line() const;

    /// The scene or line the editor selects, or null when the selection is
    /// empty.
    [[nodiscard]] data::script_scene_entry *selected_scene() const;

    /// Starts the music and voice of one previewed line.
    void start_preview_line(script_state &state, const data::map *map,
                            std::size_t scene,
                            const data::script_line *line) const;

    /// Stops the preview channel and forgets the pending decode.
    void stop_voice_preview(script_state &state) const;

    /// Advances the mask through its cover, hold and reveal phases.
    void update_preview_black(script_state &state, float delta) const;

    /// Applies a finished decode and advances the remaining playback time.
    void update_voice_preview(script_state &state, float delta) const;

  private:
    static void sync_stage_preview(core::game &game, engine::ui::frame &frame,
                                   script_state &state);

    static void draw_stage_layers(core::game &game, engine::ui::frame &frame,
                                  script_state &state);

    static void draw_script_list_rows(core::game &game,
                                      engine::ui::frame &frame,
                                      const engine::ui::rect &content);

    static void draw_script_list_modals(core::game &game,
                                        engine::ui::frame &frame,
                                        script_state &state);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDITOR_HOST_H
