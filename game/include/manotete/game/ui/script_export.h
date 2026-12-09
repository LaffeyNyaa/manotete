#pragma once

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui::script_export {

/** Opens the export settings dialog with the editor's defaults. */
void open_settings(core::state &game);

/** Starts fading the settings dialog out. While the overwrite prompt is open
    this only dismisses that prompt, so one Escape never discards the whole
    dialog and the answer the player was about to give. */
void close_settings(core::state &game);

/** Draws the settings dialog on top of the editor, before its modals. */
void draw_settings(core::state &game);

/** Whether the dialog is visible or still fading, so the editor keeps blocking
    input underneath it until the fade finishes. */
bool settings_open(const core::state &game);

/** Advances the running export job and reports its result in the editor. */
void update(core::state &game);

/** Draws the blocking progress dialog while the job runs. */
void draw_progress(core::state &game);

} // namespace manotete::game::ui::script_export
