#ifndef MANO_GAME_RECORDING_ACTIVITY_IDENTITY_H
#define MANO_GAME_RECORDING_ACTIVITY_IDENTITY_H

#include <stddef.h>

/// The token naming every activity lock this process holds. Created once per
/// process and borrowed; valid until the process ends. Empty on allocation
/// failure.
const char *mano_activity_identity_token(size_t *token_size);

#endif // MANO_GAME_RECORDING_ACTIVITY_IDENTITY_H
