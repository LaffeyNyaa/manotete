#ifndef MANO_GAME_ASSETS_ONLINE_VOICE_H
#define MANO_GAME_ASSETS_ONLINE_VOICE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/term.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/pcm.h"
#include "manotete/game/assets/online_voice_types.h"
#include "manotete/game/assets/voice_types.h"

/// Encodes up to `capture.max_samples` floats from `samples` as a mono 16-bit
/// RIFF/WAVE byte block at `capture.sample_rate`.
/// @return OK and the bytes, which the caller frees; ERR_ALLOC on failure.
mano_bytes_result_t
mano_asset_online_voice_encode_wav_pcm16(const float *samples,
                                         size_t sample_count,
                                         mano_asset_wav_capture_t capture);

/// Enrolls a DashScope sample at `path` and returns its deployed voice id, or
/// an empty text when unusable or cancelled. `error` receives the localized
/// reason when provided.
/// @param client DashScope client used for enrollment.
/// @param config Provider credentials and voice settings.
/// @param path Sample file to enroll; borrowed NUL-terminated path.
/// @param cancelled Cancellation predicate; may be NULL.
/// @param cancelled_user Context passed to `cancelled`.
/// @param error Optional caller buffer for the localized failure reason.
/// @param error_capacity Bytes available in `error`.
/// @return OK and the voice id, which the caller frees; on refusal returns
/// OK with an empty text, on allocation failure ERR_ALLOC.
mano_text_result_t
mano_asset_online_voice_clone(const mano_dashscope_client_t *client,
                              const mano_asset_voice_online_config_t *config,
                              const char *path, bool (*cancelled)(void *user),
                              void *cancelled_user, char *error,
                              size_t error_capacity);

/// Fish requires an existing reference id; DashScope enrolls `path` once and
/// remembers its clone in `voices`.
/// @param voices Cache of already enrolled voice ids, updated in place.
/// @param reference_id Fish reference id used when the provider is Fish.
/// @return OK and the voice id, which the caller frees; empty on refusal.
mano_text_result_t mano_asset_online_voice_ensure(
    const mano_dashscope_client_t *client,
    const mano_asset_voice_online_config_t *config, const char *path,
    mano_asset_voice_id_map_t *voices, bool (*cancelled)(void *user),
    void *cancelled_user, char *error, size_t error_capacity,
    const char *reference_id);

/// Releases the keys and voice ids held by `map`.
void mano_asset_voice_id_map_destroy(mano_asset_voice_id_map_t *map);

/// Translates `text` into `target_language` using the glossary `terms`.
/// @param out_text Receives the translated text, allocated by the callee and
/// released by the caller with `free`; untouched on failure.
/// @return True when a non-empty translation arrived.
bool mano_asset_online_voice_translate(
    const mano_dashscope_client_t *client,
    const mano_asset_voice_online_config_t *config, const char *text,
    size_t text_size, const char *target_language, size_t target_language_size,
    const mano_glossary_term_t *terms, size_t term_count,
    bool (*cancelled)(void *user), void *cancelled_user, char **out_text);

/// Synthesizes `text` in the cloned voice `voice_id`, handing every decoded
/// PCM chunk to `on_pcm`. `language_hint` is the TTS code of a translated
/// target and empty otherwise; Fish has no language field at all. `tone` asks
/// for expressive delivery on a model that supports one.
/// @return True when at least one audio chunk arrived.
bool mano_asset_online_voice_synthesize(
    const mano_dashscope_client_t *client,
    const mano_asset_voice_online_config_t *config, const char *text,
    size_t text_size, const char *voice_id, const char *language_hint,
    mano_tts_tone_t tone, bool (*cancelled)(void *user), void *cancelled_user,
    mano_pcm_chunk_fn_t on_pcm, void *on_pcm_user);

/// Fish needs an existing reference id; every other provider needs an
/// imported sample.
bool mano_asset_voice_source_available(mano_asset_voice_source_t source);

/// Whether the configured speech model accepts a tone prompt.
bool mano_asset_tts_supports_tone(mano_asset_voice_model_ref_t model);

#endif // MANO_GAME_ASSETS_ONLINE_VOICE_H
