#ifndef MANO_GAME_UI_RECORDING_WALL_CLOCK_H
#define MANO_GAME_UI_RECORDING_WALL_CLOCK_H

#include <stddef.h>
#include <stdint.h>

/// Memoizes local-time stamps printed by recording list rows and details, so
/// the same handful of instants are formatted once instead of every frame.
typedef struct mano_recording_wall_clock mano_recording_wall_clock_t;

/// @return A new clock cache, or NULL on allocation failure.
mano_recording_wall_clock_t *mano_recording_wall_clock_create(void);

/// Releases `clock`; NULL is a no-op.
void mano_recording_wall_clock_destroy(mano_recording_wall_clock_t *clock);

/// @return The process-wide clock cache, created on first use.
mano_recording_wall_clock_t *mano_recording_wall_clock_instance(void);

/// @return The cached NUL-terminated "YYYY-MM-DD HH:MM" local-time text of
/// `epoch_ms`, borrowed from `clock`; NULL on failure.
const char *mano_recording_wall_clock_text(mano_recording_wall_clock_t *clock,
                                           int64_t epoch_ms);

#endif // MANO_GAME_UI_RECORDING_WALL_CLOCK_H
