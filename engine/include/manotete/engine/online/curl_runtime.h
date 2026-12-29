#ifndef MANO_ENGINE_ONLINE_CURL_RUNTIME_H
#define MANO_ENGINE_ONLINE_CURL_RUNTIME_H

#include <stdbool.h>

/// Process-wide curl runtime: one global init whose outcome every client
/// records, so a failed init never reaches an uninitialized transfer. The
/// handle is opaque and its outcome is frozen when it is created.
typedef struct mano_curl_runtime mano_curl_runtime_t;

/// @return The one runtime every client shares, initialized on first use, or
/// NULL when it cannot be allocated.
mano_curl_runtime_t *mano_curl_runtime_instance(void);

/// @return True when `curl_global_init` succeeded; false for a NULL handle.
bool mano_curl_runtime_initialized(const mano_curl_runtime_t *runtime);

#endif // MANO_ENGINE_ONLINE_CURL_RUNTIME_H
