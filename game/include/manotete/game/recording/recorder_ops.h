#ifndef MANO_GAME_RECORDING_RECORDER_OPS_H
#define MANO_GAME_RECORDING_RECORDER_OPS_H

#include <stddef.h>

/// Finalizes recordings left behind by a crashed session, before the library
/// is first shown. Runs on a worker.
void mano_recorder_ops_recover_recordings(const char *root, size_t root_size);

#endif // MANO_GAME_RECORDING_RECORDER_OPS_H
