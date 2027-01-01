#ifndef MANO_GAME_UI_SCRIPT_WORK_HOST_H
#define MANO_GAME_UI_SCRIPT_WORK_HOST_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/script_voice.h"

typedef struct mano_game mano_game_t;
typedef struct mano_script_state mano_script_state_t;
typedef struct mano_script_work_host mano_script_work_host_t;
typedef struct mano_script_voice_job_manager mano_script_voice_job_manager_t;

/// Creates the script work host bound to `owner`; release with
/// `mano_script_work_host_destroy`.
mano_script_work_host_t *mano_script_work_host_create(mano_game_t *owner);

/// Releases `host`; NULL is a no-op.
void mano_script_work_host_destroy(mano_script_work_host_t *host);

mano_game_t *mano_script_work_host_owner(const mano_script_work_host_t *host);

/// Cancels pending work, used when leaving the editor.
void mano_script_work_host_cancel(const mano_script_work_host_t *host);

/// Starts fading the settings dialog out, or dismisses the overwrite prompt.
void mano_script_work_host_close_settings(const mano_script_work_host_t *host);

void mano_script_work_host_draw_progress(const mano_script_work_host_t *host);

/// Draws the voice panel of the script editor's right column.
void mano_script_work_host_draw_right_column(
    const mano_script_work_host_t *host, const mano_frame_t *frame,
    const mano_script_state_t *state, float alpha);

void mano_script_work_host_draw_settings(const mano_script_work_host_t *host);

/// Generates and stores the voice of one line; runs asynchronously.
void mano_script_work_host_generate(const mano_script_work_host_t *host,
                                    mano_script_voice_line_target_t target);

/// Generates every line that can produce a voice.
void mano_script_work_host_generate_all(const mano_script_work_host_t *host);

/// Opens the export settings dialog with the editor's defaults.
void mano_script_work_host_open_settings(const mano_script_work_host_t *host);

/// Removes the stored voice file of one line.
void mano_script_work_host_remove(const mano_script_work_host_t *host,
                                  mano_script_voice_line_target_t target);

/// Advances the running export job and reports its result in the editor.
void mano_script_work_host_export_update(const mano_script_work_host_t *host);

/// @return The batch state owned by the host, or NULL when none was created.
mano_script_voice_job_manager_t *
mano_script_work_host_find_voice_jobs(const mano_script_work_host_t *host);

/// @return The batch state owned by the host, created on first use.
mano_script_voice_job_manager_t *
mano_script_work_host_voice_jobs(mano_script_work_host_t *host);

/// Polls background jobs and updates the editor status.
void mano_script_work_host_voice_update(const mano_script_work_host_t *host);

#endif // MANO_GAME_UI_SCRIPT_WORK_HOST_H
