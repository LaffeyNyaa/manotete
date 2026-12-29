#ifndef MANO_GAME_UI_SCRIPT_VOICE_JOB_H
#define MANO_GAME_UI_SCRIPT_VOICE_JOB_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/inference/bridge_types.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/online_voice.h"

typedef struct mano_script_voice_job mano_script_voice_job_t;
typedef struct mano_script_voice_job_manager mano_script_voice_job_manager_t;

/// How far one voice job got before it stopped.
typedef enum mano_script_voice_failure {
    MANO_SCRIPT_VOICE_FAILURE_NONE = 0,
    MANO_SCRIPT_VOICE_FAILURE_ASSET,
    MANO_SCRIPT_VOICE_FAILURE_BACKEND
} mano_script_voice_failure_t;

/// The worker stage shown to the editor while a voice job runs.
typedef enum mano_script_voice_phase {
    MANO_SCRIPT_VOICE_PHASE_IDLE = 0,
    MANO_SCRIPT_VOICE_PHASE_LOAD_TRANSLATION,
    MANO_SCRIPT_VOICE_PHASE_TRANSLATE,
    MANO_SCRIPT_VOICE_PHASE_PREPARE,
    MANO_SCRIPT_VOICE_PHASE_SYNTHESIZE,
    MANO_SCRIPT_VOICE_PHASE_ENCODE
} mano_script_voice_phase_t;

/// Everything a worker needs, captured on the main thread before submission.
struct mano_script_voice_job {
    size_t scene_index;
    size_t line_index;
    char *script_id;
    char *text;
    char *voice_sample;
    char *reference_id;
    char *language;
    char *target_language;
    char *terms_storage;
    mano_glossary_term_t *terms;
    size_t term_count;
    char *voice_rel;
    char *voice_abs;
    char *voice_dir_abs;
    bool mt_online;
    mano_tts_tone_t tone;
    mano_asset_voice_online_config_t online_config;
    atomic_bool *cancelled;
    mano_script_voice_failure_t error;
    char *spoken_text;
    bool done;
};

/// The editor's background voice work; the game owns exactly one through its
/// script work host, so a worker always finishes before the sessions drop.
struct mano_script_voice_job_manager {
    atomic_bool cancelled;
    atomic_int phase;
    mano_script_voice_job_t **running;
    size_t running_count;
    size_t running_capacity;
    mano_script_voice_job_t **done;
    size_t done_count;
    size_t done_capacity;
    mano_bridge_t *local_bridge;
    mano_dashscope_client_t *online_client;
    mano_asset_voice_id_map_t online_voices;
    size_t failed;
    size_t asset_failed;
    bool has_status_phase;
    int status_phase;
    size_t status_line;
    size_t status_total;
};

/// Releases `job` and every block it owns; NULL is a no-op.
void mano_script_voice_job_destroy(mano_script_voice_job_t *job);

/// Initializes `manager`; call `mano_script_voice_job_manager_destroy` to
/// release.
void mano_script_voice_job_manager_init(
    mano_script_voice_job_manager_t *manager);

/// Releases every job and session owned by `manager`.
void mano_script_voice_job_manager_destroy(
    mano_script_voice_job_manager_t *manager);

/// @return The localized key of the stage `value` displays.
const char *mano_script_voice_phase_key(mano_script_voice_phase_t value);

/// Records the worker's stage for the editor status line.
void mano_script_voice_set_phase(mano_script_voice_job_manager_t *manager,
                                 mano_script_voice_phase_t value);

/// Runs one synthesis entirely on a worker; never touches shared game data.
void mano_script_voice_run_job(mano_script_voice_job_manager_t *manager,
                               mano_script_voice_job_t *job);

#endif // MANO_GAME_UI_SCRIPT_VOICE_JOB_H
