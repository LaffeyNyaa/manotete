#ifndef MANOTETE_GAME_UI_SCRIPT_WORK_HOST_H
#define MANOTETE_GAME_UI_SCRIPT_WORK_HOST_H

#include <deque>
#include <memory>
#include <vector>

#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/script_voice_panel.h"

namespace manotete::game::ui {
/// UI behaviour for this screen domain, driven through its game owner.
class script_work_host {
  public:
    explicit script_work_host(core::game &owner);

    ~script_work_host();
    script_work_host(const script_work_host &) = delete;
    script_work_host &operator=(const script_work_host &) = delete;
    script_work_host(script_work_host &&) = delete;
    script_work_host &operator=(script_work_host &&) = delete;

    [[nodiscard]] core::game &owner() const;

    /// Cancels pending work, used when leaving the editor.
    void cancel() const;

    /// Starts fading the settings dialog out. While the overwrite prompt is
    /// open this only dismisses that prompt, so one Escape never discards the
    /// whole dialog and the answer the player was about to give.
    void close_settings() const;

    void draw_progress() const;

    /// Draws the voice panel of the script editor's right column: the two
    /// online API rows and the generation actions, faded by `alpha` with the
    /// chrome.
    void draw_right_column(frame &frame, script_state &state,
                           float alpha) const;

    void draw_settings() const;

    /// Generates and stores the voice of one line; runs asynchronously.
    void generate(const script_voice::script_line_target &target) const;

    /// Generates every line that can produce a voice: no stored voice yet, a
    /// speaker with a voice sample, and non-blank text.
    void generate_all() const;

    /// Opens the export settings dialog with the editor's defaults.
    void open_settings() const;

    /// Removes the stored voice file of one line.
    void remove(const script_voice::script_line_target &target) const;

    /// Advances the running export job and reports its result in the editor.
    void script_export_update() const;

    /// Polls background jobs and updates the editor status.
    void script_voice_update() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_WORK_HOST_H
