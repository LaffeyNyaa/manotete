#ifndef MANO_ENGINE_VIDEO_MF_FOUNDATION_H
#define MANO_ENGINE_VIDEO_MF_FOUNDATION_H

#include <stdbool.h>

/// @return True when the calling thread has a usable COM apartment, starting
/// a multithreaded one on first use; a thread already in another apartment
/// stays usable because that is how the original `com_apartment` treated
/// `RPC_E_CHANGED_MODE`.
bool mano_mf_com_ready(void);

/// @return True when COM is usable on this thread and the process-wide Media
/// Foundation startup succeeded, which runs once on first call.
bool mano_mf_ready(void);

#endif // MANO_ENGINE_VIDEO_MF_FOUNDATION_H
