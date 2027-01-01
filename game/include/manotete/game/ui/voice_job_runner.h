#ifndef MANO_GAME_UI_VOICE_JOB_RUNNER_H
#define MANO_GAME_UI_VOICE_JOB_RUNNER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct mano_game mano_game_t;
typedef struct mano_online_voices_modal mano_online_voices_modal_t;

/// Parameters of one voice operation; the worker owns its copy so no job
/// object has to outlive it. Every text is owned by the call.
typedef struct mano_voice_call {
    char *api_key;
    char *voice_id;
    bool delete_operation;
    bool delete_all_operation;
    char *screen;
    uint64_t session;

    /// Set when the worker died before posting its completion, so the dropped
    /// job is at least recorded on the call that outlives it.
    bool dropped;
} mano_voice_call_t;

/// Releases the owned texts of `call` and zeroes it; NULL is a no-op.
void mano_voice_call_destroy(mano_voice_call_t *call);

/// Queues `call` on the game's online task pool and adds its job to `voices`
/// only after the task was accepted. A failed submit shows `failure_key` in
/// the shared error dialog and leaves `voices` untouched.
void mano_voice_job_runner_submit(const mano_game_t *game,
                                  const mano_online_voices_modal_t *voices,
                                  mano_voice_call_t call,
                                  const char *failure_key,
                                  size_t failure_key_size);

#endif // MANO_GAME_UI_VOICE_JOB_RUNNER_H
