#ifndef MANO_ENGINE_ONLINE_DASHSCOPE_H
#define MANO_ENGINE_ONLINE_DASHSCOPE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/term.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/online/dashscope_types.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/pcm.h"
#include "manotete/engine/online/translation.h"

#define MANO_DASHSCOPE_TTS_FLASH_MODEL_ID "cosyvoice-v3.5-flash"

#define MANO_DASHSCOPE_TTS_ALT_MODEL_ID "qwen-audio-3.1-tts-plus"

#define MANO_DASHSCOPE_TTS_ALT_FLASH_MODEL_ID "qwen-audio-3.1-tts-flash"

#define MANO_DASHSCOPE_MT_FLASH_MODEL_ID "qwen-mt-flash"

#define MANO_DASHSCOPE_MT_LITE_MODEL_ID "qwen-mt-lite"

/// Number of speech model ids in `mano_dashscope_tts_model_ids`.
#define MANO_DASHSCOPE_TTS_MODEL_COUNT 4U

/// Number of translation model ids in
/// `mano_dashscope_mt_model_ids`.
#define MANO_DASHSCOPE_MT_MODEL_COUNT 3U

/// Number of speech language codes in
/// `mano_dashscope_tts_language_hints`.
#define MANO_DASHSCOPE_TTS_LANGUAGE_HINT_COUNT 16U

/// Speech model ids in dropdown order: each family's default before its fast
/// variant, so the default model comes first.
extern const char *const
    mano_dashscope_tts_model_ids[MANO_DASHSCOPE_TTS_MODEL_COUNT];

/// Translation model ids in dropdown order, the default model first.
extern const char *const
    mano_dashscope_mt_model_ids[MANO_DASHSCOPE_MT_MODEL_COUNT];

/// Speech language codes DashScope accepts as `input.language_hints`; a code
/// outside this set must be omitted so the service detects the language
/// itself.
extern const char *const
    mano_dashscope_tts_language_hints[MANO_DASHSCOPE_TTS_LANGUAGE_HINT_COUNT];

/// Returns the stored key, falling back to the provider's default environment
/// variable when the stored key is empty. An empty provider counts as the
/// default vendor, so the environment variable is still consulted.
/// @param source Stored key paired with the provider it belongs to.
/// @return OK with the key owned and NUL-terminated (empty when nothing is
/// configured), ERR_INVALID for a NULL text with a non-zero size, ERR_ALLOC,
/// or the environment lookup's status.
mano_text_result_t mano_resolve_api_key(mano_api_key_source_t source);

/// Builds the SSE speech request; `speech->language_hint` becomes
/// `input.language_hints` only when it is a supported speech code, so an
/// untranslated utterance lets the service detect the language itself.
/// `speech->instruction` becomes `input.instruction`, the natural-language
/// prompt every CosyVoice 3.5 and Qwen-Audio-TTS voice accepts; empty leaves
/// the service's own delivery unchanged.
/// @param speech Borrowed speech configuration.
/// @return OK with `request` owned by the caller (release it with
/// `mano_http_request_destroy`), ERR_INVALID for a NULL
/// `speech` or a borrowed text that is NULL with a non-zero size, or
/// ERR_ALLOC.
mano_http_request_result_t
mano_dashscope_tts_request(const mano_dashscope_speech_t *speech);

/// Releases the three strings of `entry` and zeroes it; NULL is a no-op.
void mano_dashscope_voice_entry_destroy(mano_dashscope_voice_entry_t *entry);

/// Destroys every entry of a voice list, then the run itself; NULL is a
/// no-op.
void mano_dashscope_voice_list_destroy(mano_dashscope_voice_list_t *entries);

/// Client for the online speech synthesis, translation and voice enrollment
/// services. The handle is opaque and owns its HTTP transport; it is not
/// shared between threads.
typedef struct mano_dashscope_client mano_dashscope_client_t;

/// Creates a client.
/// @return The new handle, or NULL when it cannot be allocated.
mano_dashscope_client_t *mano_dashscope_client_create(void);

/// Releases `client`; NULL is a no-op.
void mano_dashscope_client_destroy(mano_dashscope_client_t *client);

/// Streams speech synthesis and hands every decoded PCM chunk to `on_chunk`
/// at 48 kHz. `language_hint` is only ever a translated target's code; empty
/// or unsupported leaves detection to the service. `instruction` carries the
/// delivery prompt, or empty for the voice's default. `cancelled` is polled
/// during the call and aborts it; `user` is passed back unchanged to both
/// callbacks.
/// @return True when at least one PCM chunk was delivered and the stream was
/// not cancelled or aborted; false otherwise. Failures are logged at warning
/// level and never escape.
bool mano_dashscope_client_tts_stream(const mano_dashscope_client_t *client,
                                      const mano_dashscope_speech_t *speech,
                                      mano_cancelled_fn_t cancelled,
                                      mano_pcm_chunk_fn_t on_chunk, void *user);

/// Translates text with optional glossary terms; `*out_text` is replaced with
/// a new owned block on success and left untouched otherwise (NULL stores the
/// empty text).
/// @param client Client to post through.
/// @param call Borrowed translation request.
/// @param terms Borrowed glossary terms; NULL with a zero count is allowed.
/// @param term_count Number of terms.
/// @param cancelled Polled during the transfer; may be NULL.
/// @param user Passed back unchanged to `cancelled`.
/// @param out_text Receives the translated text on success; the caller frees
/// the previous value and the new one.
/// @return True when the service returned translated text (which may be
/// empty); false when cancelled, on failure or on an allocation failure.
/// Failures are logged at warning level and never escape.
bool mano_dashscope_client_translate(const mano_dashscope_client_t *client,
                                     const mano_translation_call_t *call,
                                     const mano_glossary_term_t *terms,
                                     size_t term_count,
                                     mano_cancelled_fn_t cancelled, void *user,
                                     char **out_text);

/// Enrolls a voice from WAV sample bytes and returns its id.
/// @param client Client to post through.
/// @param api_key Borrowed bearer key.
/// @param enrollment Model and prefix to enroll under.
/// @param wav_bytes Borrowed WAV sample bytes.
/// @return OK with `voice_id` owned, ERR_INVALID for a NULL `client` or a
/// borrowed text that is NULL with a non-zero size, ERR_ALLOC, ERR_RANGE
/// when the response exceeded the body limit, ERR_STATE when the request was
/// cancelled, ERR_IO when the transfer failed, or ERR_PARSE when the service
/// refused the request or returned no voice id.
mano_text_result_t
mano_dashscope_client_voice_create(const mano_dashscope_client_t *client,
                                   const char *api_key, size_t api_key_size,
                                   mano_voice_enrollment_t enrollment,
                                   const uint8_t *wav_bytes, size_t wav_size);

/// Lists every enrolled voice matching the prefix, paging until the service
/// reports no more entries.
/// @param client Client to post through.
/// @param api_key Borrowed bearer key.
/// @param prefix Borrowed voice id prefix filter.
/// @return OK with `entries` owned (release them with
/// `mano_dashscope_voice_list_destroy`, which takes the run
/// struct itself), ERR_INVALID for a NULL `client` or a borrowed text that is
/// NULL with a non-zero size, ERR_ALLOC, ERR_RANGE when a response exceeded
/// the body limit, ERR_STATE when a request was cancelled, ERR_IO when a
/// transfer failed, or ERR_PARSE when the service refused a request or
/// returned a malformed page.
mano_dashscope_voice_list_result_t
mano_dashscope_client_voice_list(const mano_dashscope_client_t *client,
                                 const char *api_key, size_t api_key_size,
                                 const char *prefix, size_t prefix_size);

/// Deletes an enrolled voice.
/// @param client Client to post through.
/// @param api_key Borrowed bearer key.
/// @param voice_id Borrowed voice id to delete.
/// @return OK, ERR_INVALID for a NULL `client` or a borrowed text that is
/// NULL with a non-zero size, ERR_ALLOC, ERR_RANGE when the response exceeded
/// the body limit, ERR_STATE when the request was cancelled, ERR_IO when the
/// transfer failed, or ERR_PARSE when the service refused the request.
mano_status_t
mano_dashscope_client_voice_delete(const mano_dashscope_client_t *client,
                                   const char *api_key, size_t api_key_size,
                                   const char *voice_id, size_t voice_id_size);

#endif // MANO_ENGINE_ONLINE_DASHSCOPE_H
