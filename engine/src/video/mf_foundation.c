#include "manotete/engine/video/mf_foundation.h"

#if defined(_WIN32)

#include <stdbool.h>
#include <threads.h>

#define NOMINMAX
#include <mfapi.h>
#include <windows.h>

// Process-wide startup lives behind one gate, so concurrent first opens still
// call MFStartup exactly once. The flag is the C form of the original
// `mf_foundation::impl` state.
typedef struct mano_mf_startup {
    once_flag once;
    bool initialized;
} mano_mf_startup_t;

static mano_mf_startup_t *mf_startup(void) {
    static mano_mf_startup_t startup = {ONCE_FLAG_INIT, false};
    return &startup;
}

static void start_media_foundation(void) {
    mf_startup()->initialized =
        SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_FULL));
}

// Each thread joins the multithreaded apartment on its first encoder call.
// The original thread_local wrapper also called CoUninitialize at thread exit,
// which C17 cannot hook, so the apartment stays for the life of the thread.
static bool com_thread_ready(void) {
    static _Thread_local bool com_initialized = false;
    static _Thread_local bool com_usable = false;

    if (!com_initialized) {
        const HRESULT result = CoInitializeEx(NULL, COINIT_MULTITHREADED);
        com_usable = SUCCEEDED(result) || result == RPC_E_CHANGED_MODE;
        com_initialized = true;
    }

    return com_usable;
}

bool mano_mf_com_ready(void) { return com_thread_ready(); }

bool mano_mf_ready(void) {
    if (!com_thread_ready()) {
        return false;
    }

    mano_mf_startup_t *startup = mf_startup();
    call_once(&startup->once, start_media_foundation);
    return startup->initialized;
}

#else

// Media Foundation only exists on Windows; the declaration keeps this
// translation unit non-empty elsewhere.
extern int mano_mf_foundation_stub;

#endif
