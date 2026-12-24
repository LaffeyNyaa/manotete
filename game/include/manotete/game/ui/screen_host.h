#ifndef MANOTETE_GAME_UI_SCREEN_HOST_H
#define MANOTETE_GAME_UI_SCREEN_HOST_H

#include <deque>
#include <memory>
#include <vector>

#include "manotete/game/core/game.h"
#include "manotete/game/ui/about.h"
#include "manotete/game/ui/asset_path.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/export_result.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui {
/// UI behaviour for this screen domain, driven through its game owner.
class screen_host {
  public:
    explicit screen_host(core::game &owner);

    ~screen_host();
    screen_host(const screen_host &) = delete;
    screen_host &operator=(const screen_host &) = delete;
    screen_host(screen_host &&) = delete;
    screen_host &operator=(screen_host &&) = delete;

    [[nodiscard]] core::game &owner() const;

    /// Commits the name field once it loses focus or its edit is submitted; the
    /// rename moves the folder and follows into every reference, or changes
    /// nothing, puts the stored name back and reports why in the error dialog.
    /// Returns whether a rename was applied.
    [[nodiscard]] bool commit_rename_field(const rename_commit &commit) const;

    [[nodiscard]] std::string delete_confirm_text() const;

    /// Draws the embedded license list on the left and the selected component's
    /// license on the right, both scrolling on their own.
    void draw_about() const;

    void draw_character_list() const;

    void draw_map_list() const;

    void draw_menu() const;

    /// Draws the frame rate readout and the dialogs that sit above every
    /// screen, including the import progress and the shared error dialog.
    void draw_overlays() const;

    void draw_settings() const;

    /// The texture of an asset path relative to the game data root; its texture
    /// is empty until the worker finished decoding it.
    [[nodiscard]] image load_image(std::string_view relative) const;

    /// Drains the filesystem failures the engine recorded this frame into the
    /// shared error dialog, with the same admission rules as `show_error`: the
    /// visible dialog drops them, one still fading out lets them wait behind
    /// it. Every failure was already logged where it happened.
    void pump_file_failures() const;

    void release_screen_assets(core::screen from) const;

    /// Shows the localized reason a rename was rejected in the shared error
    /// dialog under the localized `title_key`.
    void report_name_error(std::string_view title_key, std::string_view reason,
                           std::string_view name) const;

    /// Reports the finished export job in the editor: a success message
    /// carrying the saved path, or the shared error dialog naming the localized
    /// reason while the technical detail and path go to the log. The caller
    /// runs it once the progress dialog has faded out, so the result never
    /// appears under it.
    void report_result() const;

    /// Resolves an asset path stored relative to the user directory into the
    /// absolute cache key, memoised because a screen asks for the same paths
    /// every frame and the join only moves when the store switches its user
    /// directory.
    [[nodiscard]] const std::string &
    resolve_asset_path(std::string_view relative) const;

    /// The cache key of a stored asset path: an absolute path passes through
    /// unchanged, a relative one joins the user directory.
    [[nodiscard]] std::string_view
    screen_asset_path(const std::string &path) const;

    /// Requests the screen's textures and reports when all have settled.
    [[nodiscard]] bool screen_assets_ready(core::screen target) const;

    /// The same check for a list that persists between frames: `paths` and
    /// `revision` cache the screen's texture paths until a package import
    /// changes the data, so a large list is not rebuilt on every frame while it
    /// loads.
    [[nodiscard]] bool screen_assets_ready(core::screen target,
                                           std::vector<std::string> &paths,
                                           std::size_t &revision) const;

    /// Requests these stored paths and reports when all have settled; a path
    /// may already be a cache key, so a screen that keeps its list between
    /// frames does not resolve it again every frame.
    [[nodiscard]] bool
    screen_paths_ready(const std::vector<std::string> &paths) const;

    /// Shows the shared error dialog. A dialog still on screen keeps the text
    /// the player has not read yet and the new message is dropped; one that is
    /// only fading out queues the message, which opens once the panel has fully
    /// closed, because rewriting a visible panel hides the failure it was
    /// reporting.
    /// @throws std::bad_alloc or std::runtime_error when queueing the error
    /// allocates or opens a dialog.
    void show_error(std::string title, std::string message) const;

  private:
    static void draw_about_license_list(core::game &game,
                                        engine::ui::frame &frame,
                                        const engine::ui::rect &left_panel,
                                        const engine::ui::rect &left_inner);

    static void draw_about_document(core::game &game, engine::ui::frame &frame,
                                    const engine::ui::rect &right_inner);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCREEN_HOST_H
