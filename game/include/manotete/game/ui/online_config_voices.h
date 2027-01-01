#ifndef MANO_GAME_UI_ONLINE_CONFIG_VOICES_H
#define MANO_GAME_UI_ONLINE_CONFIG_VOICES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/ui/online_api_dialog_types.h"

typedef struct mano_game mano_game_t;

/// One voice operation queued for a background worker.
typedef struct mano_online_voice_job_target {
    const char *api_key;
    size_t api_key_size;
    const char *voice_id;
    size_t voice_id_size;
    bool delete_operation;
    bool delete_all_operation;
    const char *screen;
    size_t screen_size;
    uint64_t session;
} mano_online_voice_job_target_t;

/// Appends an owned copy of `target` to `jobs`.
/// @return True when the job was queued; false on allocation failure.
bool mano_online_voice_jobs_submit(
    mano_online_voice_job_list_t *jobs,
    const mano_online_voice_job_target_t *target);

/// Marks every queued job unwanted.
void mano_online_voice_jobs_cancel(const mano_online_voice_job_list_t *jobs);

/// Reports a localized online voice failure through the shared error dialog.
void mano_online_voice_report_error(const mano_game_t *game, const char *key,
                                    size_t key_size);

#endif // MANO_GAME_UI_ONLINE_CONFIG_VOICES_H
