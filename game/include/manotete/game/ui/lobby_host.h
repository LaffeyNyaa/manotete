#ifndef MANOTETE_GAME_UI_LOBBY_HOST_H
#define MANOTETE_GAME_UI_LOBBY_HOST_H

#include <deque>
#include <memory>
#include <vector>

#include "manotete/game/core/game.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_dialogs.h"
#include "manotete/game/ui/lobby_list.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/new_game_roles.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/online_config_fields.h"
#include "manotete/game/ui/online_config_voices.h"
#include "manotete/game/ui/recording_manager.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui {
/// UI behaviour for this screen domain, driven through its game owner.
class lobby_host {
  public:
    explicit lobby_host(core::game &owner);

    ~lobby_host();
    lobby_host(const lobby_host &) = delete;
    lobby_host &operator=(const lobby_host &) = delete;
    lobby_host(lobby_host &&) = delete;
    lobby_host &operator=(lobby_host &&) = delete;

    [[nodiscard]] core::game &owner() const;

    /// Closes the host role list and discards the edits made since it opened.
    void cancel_role_modal() const;

    void clamp_selection(recording_manager_state &state) const;

    /// Closes the host role list and keeps the edited list.
    void confirm_role_modal() const;

    /// Advances the fades, polls the voice operations and draws the dialogs
    /// over the screen; `voices_screen` tags this screen's voice operations.
    /// Call it every frame while the screen exists, even with no dialog open,
    /// so every finished operation always meets its opening.
    void draw(online_api_state &state, std::string_view voices_screen) const;

    void draw_delete_dialog(frame &frame, recording_manager_state &state) const;

    void draw_details_column(frame &frame, recording_manager_state &state,
                             const column_boxes &boxes) const;

    void draw_join() const;

    void draw_list_column(frame &frame, recording_manager_state &state,
                          const column_boxes &boxes) const;

    void draw_loading() const;

    void draw_new() const;

    /// Draws the online API config and cloned voice modals and applies the
    /// results of their background voice operations.
    void draw_online_modals(new_game_state &state) const;

    /// Draws the recording manager screen.
    void draw_recording_manager() const;

    void draw_rename_dialog(frame &frame, recording_manager_state &state) const;

    void draw_role_select() const;

    /// Draws the dialog that adds a server address to the saved list; it blocks
    /// the page while it is open and takes no input until `interactive` and
    /// settled.
    void draw_server_add_dialog(frame &frame, float opacity,
                                bool interactive) const;

    /// Draws the confirmation dialog that removes the chosen saved server.
    void draw_server_delete_dialog(frame &frame, float opacity,
                                   bool interactive) const;

    /// Draws the saved-server list and its toolbar on the join screen;
    /// `opacity` fades the whole body with the view and `interactive` stays
    /// false until the view has settled.
    void draw_server_list(float opacity, bool interactive) const;

    /// Enters the recording manager, releasing whatever screen state it still
    /// holds and starting a fresh background scan.
    void enter_recording_manager() const;

    /// Opens the configuration modal of `dialog` with a draft filled from the
    /// settings; ignored while any dialog of `state` already shows.
    void open_config(online_api_state &state,
                     online_config_dialog dialog) const;

    /// Opens the online API config modal of `dialog`, refilled from the
    /// settings.
    void open_online_config(new_game_state &state,
                            online_config_dialog dialog) const;

    /// Opens the host role list, snapshotting the prepared roles so cancel can
    /// restore them.
    void open_role_modal(new_game_state &state) const;

    /// Collects the finished operations and applies their result while
    /// `active`; call it every frame while the screen exists, even with the
    /// list closed, so its finished operations keep meeting their opening.
    void poll(online_config_fields::voices value, bool active) const;

    /// Drops the prepared host roles whose character has been deleted.
    void prune_missing_roles() const;

    /// Queues the deletion of one cloned voice of the account.
    void queue_delete(online_config_fields::voices value,
                      const std::string &voice_id) const;

    /// Queues deleting every cloned voice of the account.
    void queue_delete_all(online_config_fields::voices value) const;

    /// Queues the account's cloned voice list; the caller has already resolved
    /// a non-empty key.
    void queue_list(online_config_fields::voices value) const;

    /// Resolves `key` through the provider environment fallback and queues the
    /// account's cloned voice list; an unresolvable key clears the list instead
    /// of sending a request that cannot succeed.
    void reload(online_config_fields::voices value,
                const std::string &key) const;

    /// Queues the deletion of the voice at `index`; ignored while another
    /// operation runs.
    void remove(online_config_fields::voices value, std::size_t index) const;

    /// Queues deleting every cloned voice of the account; ignored while another
    /// operation runs or the list is empty.
    void remove_all(online_config_fields::voices value) const;

    /// @throws std::bad_alloc or std::runtime_error when queueing or showing
    /// the error. Reports a failed voice operation through the shared error
    /// dialog.
    void show_error(std::string_view key) const;

    /// Fills the state of the speech, translation and computer player rows,
    /// dropping a translation that a missing speech synthesis no longer allows;
    /// returns whether a stored option changed and must be saved.
    bool sync_voice_options(voice_row_state &rows) const;

    /// Applies a click on the translation switch and persists it at once,
    /// because the stored backend is authoritative; ignored for a pinned stage.
    void toggle_online(online_config_dialog dialog) const;

    /// Applies a click on the inline online switch of one voice row.
    void toggle_voice_online(online_config_dialog dialog) const;

    /// Applies a click on the main switch of one row.
    void toggle_voice_row(online_config_dialog dialog) const;

    /// Draws the host role list modal while it is open or still fading out.
    /// @param frame Frame that owns the modal's widgets and surfaces.
    /// @param state New-game state holding the role lists and modal fade.
    /// @throws std::bad_alloc when a container grows.
    void draw_role_modal(engine::ui::frame &frame, new_game_state &state) const;

  private:
    static void draw_server_rows(core::game &game, engine::ui::frame &frame,
                                 const engine::ui::rect &list_area,
                                 float opacity, bool interactive);

    std::optional<std::size_t>
    draw_role_modal_rows(engine::ui::frame &frame, new_game_state &state,
                         const role_modal_boxes &boxes) const;

    static dialog_action draw_role_modal_footer(engine::ui::frame &frame,
                                                const role_modal_boxes &boxes,
                                                float opacity);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LOBBY_HOST_H
