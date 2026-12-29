#ifndef MANO_GAME_UI_VOICE_PREVIEW_H
#define MANO_GAME_UI_VOICE_PREVIEW_H

#include <stdbool.h>
#include <stddef.h>

typedef struct mano_audio mano_audio_t;

/// One dry voice preview a screen runs: the clip decodes off the main thread
/// and sounds under a dedicated audio owner, so stopping it never cuts a voice
/// another owner started. Screens reuse it for their own audition instead of
/// writing the decode, countdown and teardown again.
typedef struct mano_voice_preview mano_voice_preview_t;

/// @return A new idle preview, or NULL on allocation failure.
mano_voice_preview_t *mano_voice_preview_create(void);

/// Stops any sounding preview, joins pending decodes and releases `preview`.
/// NULL is a no-op.
void mano_voice_preview_destroy(mano_voice_preview_t *preview);

/// Decodes and then plays the file at `path`, which the caller resolves from
/// the stored relative path; `source` names the item the preview belongs to,
/// so the caller stops it once that item is no longer selected. A preview
/// already running is stopped first.
void mano_voice_preview_play(mano_voice_preview_t *preview, mano_audio_t *audio,
                             const char *source, size_t source_size,
                             const char *path, size_t path_size);

/// Applies a finished decode and advances the remaining play time.
void mano_voice_preview_update(mano_voice_preview_t *preview, float delta);

/// Stops the audible preview and drops the pending decode.
void mano_voice_preview_stop(mano_voice_preview_t *preview);

/// @return True when the preview is decoding or still audible.
bool mano_voice_preview_active(const mano_voice_preview_t *preview);

/// @return The borrowed NUL-terminated item the running preview belongs to,
/// or an empty string while idle.
const char *mano_voice_preview_source(const mano_voice_preview_t *preview);

/// @return Whether the last decode produced nothing playable; clears the flag.
bool mano_voice_preview_failed(mano_voice_preview_t *preview);

#endif // MANO_GAME_UI_VOICE_PREVIEW_H
