#ifndef MANO_GAME_ASSETS_VOICE_RUNTIME_H
#define MANO_GAME_ASSETS_VOICE_RUNTIME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <threads.h>

#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/online_voice_types.h"
#include "manotete/game/assets/voice_pipeline_types.h"
#include "manotete/game/assets/voice_types.h"

/// Everything the loader thread, the worker thread and the public API share;
/// the public voice handle owns exactly one.
typedef struct mano_asset_voice_runtime mano_asset_voice_runtime_t;

/// Thread body run by the runtime's loader or worker thread.
typedef void (*mano_asset_voice_runtime_thread_fn_t)(
    mano_asset_voice_runtime_t *runtime);

/// Creates an empty runtime with a mutex, condition variable and online client.
mano_asset_voice_runtime_t *mano_asset_voice_runtime_create(void);

/// Cancels, joins both threads and releases everything the runtime owns.
void mano_asset_voice_runtime_destroy(mano_asset_voice_runtime_t *runtime);

/// Locks the runtime mutex; NULL is a no-op.
void mano_asset_voice_runtime_lock(mano_asset_voice_runtime_t *runtime);

/// Unlocks the runtime mutex; NULL is a no-op.
void mano_asset_voice_runtime_unlock(mano_asset_voice_runtime_t *runtime);

/// Atomically releases the mutex and waits until a predicate the caller
/// rechecks under the lock becomes true.
void mano_asset_voice_runtime_wait(mano_asset_voice_runtime_t *runtime);

/// Wakes every thread waiting on the runtime condition.
void mano_asset_voice_runtime_notify_all(mano_asset_voice_runtime_t *runtime);

/// Starts the loader and worker threads with the given configuration.
/// @return True when both required threads started; false on allocation or
/// thread failure, with the runtime left cancelled.
bool mano_asset_voice_runtime_start(
    mano_asset_voice_runtime_t *runtime, bool load_translation, bool mt_online,
    const mano_asset_voice_online_config_t *online_config, bool start_loader,
    mano_asset_voice_runtime_thread_fn_t loader,
    mano_asset_voice_runtime_thread_fn_t worker);

/// @return Cancellation flag, safe to read from any thread.
bool mano_asset_voice_runtime_is_cancelled(
    const mano_asset_voice_runtime_t *runtime);

/// Sets the cancellation flag.
void mano_asset_voice_runtime_cancel(mano_asset_voice_runtime_t *runtime);

/// @return Whether a local translation model is required.
bool mano_asset_voice_runtime_local_needed(
    const mano_asset_voice_runtime_t *runtime);

mano_asset_voice_state_t
mano_asset_voice_runtime_state(const mano_asset_voice_runtime_t *runtime);

void mano_asset_voice_runtime_set_state(mano_asset_voice_runtime_t *runtime,
                                        mano_asset_voice_state_t state);

mano_asset_voice_phase_t
mano_asset_voice_runtime_phase(const mano_asset_voice_runtime_t *runtime);

void mano_asset_voice_runtime_set_phase(mano_asset_voice_runtime_t *runtime,
                                        mano_asset_voice_phase_t phase);

bool mano_asset_voice_runtime_stopping(
    const mano_asset_voice_runtime_t *runtime);

void mano_asset_voice_runtime_set_stopping(mano_asset_voice_runtime_t *runtime,
                                           bool value);

bool mano_asset_voice_runtime_local_loading(
    const mano_asset_voice_runtime_t *runtime);

void mano_asset_voice_runtime_set_local_loading(
    mano_asset_voice_runtime_t *runtime, bool value);

bool mano_asset_voice_runtime_preparing(
    const mano_asset_voice_runtime_t *runtime);

void mano_asset_voice_runtime_set_preparing(mano_asset_voice_runtime_t *runtime,
                                            bool value);

bool mano_asset_voice_runtime_load_translation(
    const mano_asset_voice_runtime_t *runtime);

bool mano_asset_voice_runtime_mt_online(
    const mano_asset_voice_runtime_t *runtime);

/// @return Borrowed online client owned by the runtime.
const mano_dashscope_client_t *mano_asset_voice_runtime_online_client(
    const mano_asset_voice_runtime_t *runtime);

/// @return Borrowed provider configuration owned by the runtime.
const mano_asset_voice_online_config_t *mano_asset_voice_runtime_online_config(
    const mano_asset_voice_runtime_t *runtime);

/// @return Borrowed local translation bridge, or NULL.
mano_bridge_t *
mano_asset_voice_runtime_inference(const mano_asset_voice_runtime_t *runtime);

/// Replaces the local bridge, taking ownership of `bridge`.
void mano_asset_voice_runtime_set_inference(mano_asset_voice_runtime_t *runtime,
                                            mano_bridge_t *bridge);

/// @return Borrowed voice id cache.
mano_asset_voice_id_map_t *
mano_asset_voice_runtime_voice_ids(mano_asset_voice_runtime_t *runtime);

/// @return The next utterance id, starting at 1.
uint32_t
mano_asset_voice_runtime_next_utterance(mano_asset_voice_runtime_t *runtime);

/// Appends an owned request; the caller must hold the runtime lock.
/// @return True on success, false when the queue is full or allocation fails.
bool mano_asset_voice_runtime_push_request(
    mano_asset_voice_runtime_t *runtime,
    const mano_asset_voice_submission_t *submission);

/// @return Number of queued requests; caller holds the runtime lock.
size_t mano_asset_voice_runtime_request_count(
    const mano_asset_voice_runtime_t *runtime);

/// Moves the first request out into `out`; caller holds the runtime lock.
/// @return True when a request was taken.
bool mano_asset_voice_runtime_take_request(mano_asset_voice_runtime_t *runtime,
                                           mano_asset_voice_request_t *out);

/// Drops every queued request; caller holds the runtime lock.
void mano_asset_voice_runtime_clear_requests(
    mano_asset_voice_runtime_t *runtime);

/// Queues a sample path to prepare; caller holds the runtime lock.
/// @return True on success, false on allocation failure.
bool mano_asset_voice_runtime_push_prepare(mano_asset_voice_runtime_t *runtime,
                                           const char *path, size_t path_size);

/// @return Number of queued preparations; caller holds the runtime lock.
size_t mano_asset_voice_runtime_prepare_count(
    const mano_asset_voice_runtime_t *runtime);

/// Moves the first preparation into `out`, which the caller releases with
/// `free`; caller holds the runtime lock.
bool mano_asset_voice_runtime_take_prepare(mano_asset_voice_runtime_t *runtime,
                                           char **out);

/// Drops every queued preparation; caller holds the runtime lock.
void mano_asset_voice_runtime_clear_prepares(
    mano_asset_voice_runtime_t *runtime);

/// Takes ownership of `chunk` and appends it; caller holds the runtime lock.
/// @return True on success, false on allocation failure.
bool mano_asset_voice_runtime_push_result(mano_asset_voice_runtime_t *runtime,
                                          mano_asset_voice_chunk_t *chunk);

/// Moves the first result into `out`; caller holds the runtime lock.
bool mano_asset_voice_runtime_pop_result(mano_asset_voice_runtime_t *runtime,
                                         mano_asset_voice_chunk_t *out);

/// Appends a status event, dropping the oldest one at capacity; caller holds
/// the runtime lock.
void mano_asset_voice_runtime_push_status(
    mano_asset_voice_runtime_t *runtime,
    const mano_asset_voice_status_event_t *event);

/// Takes the first status event; caller holds the runtime lock.
bool mano_asset_voice_runtime_pop_status(mano_asset_voice_runtime_t *runtime,
                                         mano_asset_voice_status_event_t *out);

/// @return Whether `path` is already settled; caller holds the runtime lock.
bool mano_asset_voice_runtime_settled_has(
    const mano_asset_voice_runtime_t *runtime, const char *path,
    size_t path_size);

/// Adds `path` to the settled list; caller holds the runtime lock.
void mano_asset_voice_runtime_settled_add(mano_asset_voice_runtime_t *runtime,
                                          const char *path, size_t path_size);

/// Drops the settled list; caller holds the runtime lock.
void mano_asset_voice_runtime_settled_clear(
    mano_asset_voice_runtime_t *runtime);

/// @return Whether `path` already failed; caller holds the runtime lock.
bool mano_asset_voice_runtime_failures_has(
    const mano_asset_voice_runtime_t *runtime, const char *path,
    size_t path_size);

/// Records one failed `path` and its `reason`; caller holds the runtime lock.
/// @return True when the path was new and recorded.
bool mano_asset_voice_runtime_failures_add(mano_asset_voice_runtime_t *runtime,
                                           const char *path, size_t path_size,
                                           const char *reason);

/// @return Borrowed failure reason; caller holds the runtime lock.
const char *mano_asset_voice_runtime_failure_reason(
    const mano_asset_voice_runtime_t *runtime);

/// @return Number of failed samples; caller holds the runtime lock.
size_t mano_asset_voice_runtime_failure_count(
    const mano_asset_voice_runtime_t *runtime);

#endif // MANO_GAME_ASSETS_VOICE_RUNTIME_H
