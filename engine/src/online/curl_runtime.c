#include "manotete/engine/online/curl_runtime.h"

#include <stdbool.h>
#include <threads.h>

#include <curl/curl.h>

struct mano_curl_runtime {
    bool initialized;
};

// `curl_global_init` is process-wide and not thread-safe, so the one call runs
// inside `call_once`; the outcome is stored beside it and every client reads
// the frozen value afterwards.
static mano_curl_runtime_t g_runtime;
static once_flag g_runtime_once = ONCE_FLAG_INIT;

static void initialize_runtime(void) {
    g_runtime.initialized = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
}

mano_curl_runtime_t *mano_curl_runtime_instance(void) {
    call_once(&g_runtime_once, initialize_runtime);
    return &g_runtime;
}

bool mano_curl_runtime_initialized(const mano_curl_runtime_t *runtime) {
    return runtime != NULL && runtime->initialized;
}
