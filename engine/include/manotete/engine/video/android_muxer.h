#ifndef MANO_ENGINE_VIDEO_ANDROID_MUXER_H
#define MANO_ENGINE_VIDEO_ANDROID_MUXER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

#if defined(__ANDROID__)

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

/// The MP4 muxer and output file behind the Android encoder. The encoder feeds
/// it encoded packets, while it owns the temporary-file dance a content URI
/// target needs, so codec handling and file output stay separate. The handle
/// is opaque and owns its output stream, muxer and pending packets.
typedef struct mano_android_muxer mano_android_muxer_t;

/// @return A closed muxer, or NULL when it cannot be allocated.
mano_android_muxer_t *mano_android_muxer_create(void);

/// Releases the muxer and removes any partial file; NULL is a no-op.
void mano_android_muxer_destroy(mano_android_muxer_t *muxer);

/// Opens the output path or content URI; a failure leaves nothing to release
/// and removes any partial file.
/// @param target Filesystem path or `content://` URI, UTF-8 and borrowed for
/// the call, because the muxer copies it.
/// @param target_size Byte count of `target`, which need not be NUL-terminated.
/// @return OK, or ERR_IO when the temporary path cannot be built, the file
/// cannot be created, or the muxer cannot be constructed.
mano_status_t mano_android_muxer_open(mano_android_muxer_t *muxer,
                                      const char *target, size_t target_size);

/// @return True once the track was added.
bool mano_android_muxer_has_track(const mano_android_muxer_t *muxer,
                                  bool video);

/// Adds the codec's output format as one track and takes ownership of the
/// format, releasing it on every path.
/// @return OK, or ERR_IO when the muxer rejects the track.
mano_status_t mano_android_muxer_add_track(mano_android_muxer_t *muxer,
                                           bool video, AMediaFormat *format);

/// Starts the file once both tracks exist, or once `require_both` is false
/// and any track does, then flushes every held packet.
/// @return OK, or ERR_IO when the muxer cannot start or a held packet is
/// rejected.
mano_status_t mano_android_muxer_ensure_started(mano_android_muxer_t *muxer,
                                                bool require_both);

/// @return True once the file has been started.
bool mano_android_muxer_started(const mano_android_muxer_t *muxer);

/// Writes one encoded packet, holding it until the muxer starts.
/// @return OK, or ERR_IO when the packet is rejected or the pending limit is
/// reached.
mano_status_t mano_android_muxer_write(mano_android_muxer_t *muxer, bool video,
                                       const uint8_t *data,
                                       const AMediaCodecBufferInfo *info);

/// Stops and closes the file, publishing a content URI's temporary file to
/// its target.
/// @return OK, or ERR_IO when anything could not be finalized.
mano_status_t mano_android_muxer_finish(mano_android_muxer_t *muxer);

/// Releases the muxer and removes the partial file.
void mano_android_muxer_abort(mano_android_muxer_t *muxer);

#endif // defined(__ANDROID__)

#endif // MANO_ENGINE_VIDEO_ANDROID_MUXER_H
