#ifndef MANO_ENGINE_ONLINE_FISHAUDIO_H
#define MANO_ENGINE_ONLINE_FISHAUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/fishaudio_types.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/pcm.h"

/// Sample rate of the PCM audio Fish Audio returns and the requests ask for.
#define MANO_FISHAUDIO_SAMPLE_RATE 44100U

/// Number of model ids in `mano_fishaudio_tts_model_ids`.
#define MANO_FISHAUDIO_TTS_MODEL_COUNT 5U

/// Fish Audio speech model ids in dropdown order, the default model first.
extern const char *const
    mano_fishaudio_tts_model_ids[MANO_FISHAUDIO_TTS_MODEL_COUNT];

/// Builds the native Fish request, keeping the synthesis model header separate
/// from the speaker's reference id.
/// @param speech Borrowed speech configuration; `api_key`, `text` and `voice`
/// must be non-empty and `model` one of the listed model ids.
/// @return OK with `request` owned by the caller (release it with
/// `mano_http_request_destroy`), ERR_INVALID for a NULL
/// `speech`, a missing field or an unlisted model, or ERR_ALLOC.
mano_http_request_result_t
mano_fishaudio_tts_request(const mano_fishaudio_speech_t *speech);

/// @param response Borrowed response headers; a NULL pointer is treated as a
/// failed status with an empty content type.
/// @return True only when the response is a successful binary audio payload.
bool mano_fishaudio_audio_response(const mano_http_response_t *response);

/// Client for Fish speech using the shared HTTP transport and the same
/// streamed PCM contract as other speech providers. The handle is opaque and
/// owns its HTTP transport; it is not shared between threads.
typedef struct mano_fishaudio_client mano_fishaudio_client_t;

/// Creates a client.
/// @return The new handle, or NULL when it cannot be allocated.
mano_fishaudio_client_t *mano_fishaudio_client_create(void);

/// Releases `client`; NULL is a no-op.
void mano_fishaudio_client_destroy(mano_fishaudio_client_t *client);

/// Streams speech synthesis and hands every decoded PCM chunk to `on_chunk`
/// at `MANO_FISHAUDIO_SAMPLE_RATE`. `cancelled` is polled
/// during the call and aborts it; `user` is passed back unchanged to both
/// callbacks. Chunks of an error response (a non-2xx status or a non-audio
/// content type) are dropped.
/// @return True when at least one PCM chunk was delivered and the stream was
/// not cancelled; false otherwise. Failures are logged at warning level and
/// never escape.
bool mano_fishaudio_client_tts_stream(const mano_fishaudio_client_t *client,
                                      const mano_fishaudio_speech_t *speech,
                                      mano_cancelled_fn_t cancelled,
                                      mano_pcm_chunk_fn_t on_chunk, void *user);

#endif // MANO_ENGINE_ONLINE_FISHAUDIO_H
