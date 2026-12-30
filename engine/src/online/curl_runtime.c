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
typedef struct mano_curl_runtime_state {
    once_flag once;
    mano_curl_runtime_t runtime;
} mano_curl_runtime_state_t;

static mano_curl_runtime_state_t *curl_runtime_state(void) {
    static mano_curl_runtime_state_t state = {ONCE_FLAG_INIT, {false}};
    return &state;
}

static void initialize_runtime(void) {
    mano_curl_runtime_state_t *state = curl_runtime_state();

    state->runtime.initialized =
        curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
}

mano_curl_runtime_t *mano_curl_runtime_instance(void) {
    mano_curl_runtime_state_t *state = curl_runtime_state();
    call_once(&state->once, initialize_runtime);
    return &state->runtime;
}

bool mano_curl_runtime_initialized(const mano_curl_runtime_t *runtime) {
    return runtime != NULL && runtime->initialized;
}
