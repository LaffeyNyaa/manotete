#ifndef MANO_GAME_VIDEO_PCM_BLOCK_READER_H
#define MANO_GAME_VIDEO_PCM_BLOCK_READER_H

#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

/// Reads one interleaved PCM block from an SDL_IOStream and zero-fills the tail
/// when the stream ends before the block is complete.
typedef struct mano_video_pcm_block_reader mano_video_pcm_block_reader_t;

/// Creates a reader over `pcm`; the stream must outlive the reader. Release it
/// with `mano_video_pcm_block_reader_destroy`.
/// @return The new handle, or NULL when it cannot be allocated.
mano_video_pcm_block_reader_t *
mano_video_pcm_block_reader_create(SDL_IOStream *pcm);

/// Releases `reader`; NULL is a no-op.
void mano_video_pcm_block_reader_destroy(mano_video_pcm_block_reader_t *reader);

/// Reads `frames * 2` samples into `buffer` and returns how many samples
/// actually came from the stream; the rest of `buffer` is zeroed.
/// @param buffer Caller buffer of at least `frames * 2` int16 samples.
size_t mano_video_pcm_block_reader_read(mano_video_pcm_block_reader_t *reader,
                                        const int16_t *buffer, size_t frames);

#endif // MANO_GAME_VIDEO_PCM_BLOCK_READER_H
