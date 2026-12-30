#include "manotete/apps/console_host.h"

#include <stdlib.h>

#ifdef _WIN32
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <SDL3/SDL.h>
#include <io.h>
#include <windows.h>

// A closing terminal only waits this long for the process to end, so shutdown
// has to fit inside it.
#define MANO_CONSOLE_SHUTDOWN_GRACE_MS 1500U

typedef struct mano_console_state {
    _Atomic(bool) exit_requested;
    HANDLE shutdown_completed;
} mano_console_state_t;

// Windows control callbacks carry no user context, so the one installed handler
// reaches its state through this accessor.
static mano_console_state_t *mano_console_state_instance(void) {
    static mano_console_state_t state = {false, NULL};
    return &state;
}

static bool mano_console_request_exit(void) {
    mano_console_state_t *state = mano_console_state_instance();

    if (atomic_exchange(&state->exit_requested, true)) {
        return false;
    }

    SDL_Event quit_event = {0};
    quit_event.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit_event);
    return true;
}

static BOOL WINAPI mano_console_handle_control_event(DWORD type) {
    mano_console_state_t *state = mano_console_state_instance();

    // Returning TRUE stops the CRT's own SIGINT handler from ending the
    // process.
    switch (type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
        (void)mano_console_request_exit();
        return TRUE;

    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        (void)mano_console_request_exit();

        if (state->shutdown_completed != NULL) {
            (void)WaitForSingleObject(state->shutdown_completed,
                                      MANO_CONSOLE_SHUTDOWN_GRACE_MS);
        }

        return TRUE;

    default:
        return FALSE;
    }
}

static DWORD mano_console_stream_type(DWORD index) {
    const HANDLE handle = GetStdHandle(index);

    if (handle == NULL || handle == INVALID_HANDLE_VALUE) {
        return FILE_TYPE_UNKNOWN;
    }

    return GetFileType(handle);
}

static bool mano_console_redirected(DWORD index) {
    const DWORD type = mano_console_stream_type(index);
    return type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE;
}

static FILE *mano_console_stream_of(DWORD index) {
    if (index == STD_INPUT_HANDLE) {
        return stdin;
    }

    if (index == STD_OUTPUT_HANDLE) {
        return stdout;
    }

    return stderr;
}

static void mano_console_bind_to_console(DWORD index, const char *device,
                                         const char *mode) {
    FILE *stream = mano_console_stream_of(index);
    FILE *reopened = NULL;

    if (freopen_s(&reopened, device, mode, stream) != 0) {
        return;
    }

    const intptr_t os_handle = _get_osfhandle(_fileno(stream));

    if (os_handle == -1) {
        return;
    }

    // The CRT reports the handle it bound to the stream as a plain integer, so
    // only its bits travel back to the API.
    (void)SetStdHandle(index, (HANDLE)(uintptr_t)os_handle);
}

static void mano_console_discard_stream(DWORD index, const char *mode) {
    FILE *reopened = NULL;
    (void)freopen_s(&reopened, "NUL", mode, mano_console_stream_of(index));
}

static void mano_console_bind_stream(DWORD index, bool has_console) {
    if (mano_console_redirected(index)) {
        return;
    }

    if (index == STD_INPUT_HANDLE) {
        if (has_console) {
            mano_console_bind_to_console(index, "CONIN$", "r");
        } else {
            mano_console_discard_stream(index, "r");
        }

        return;
    }

    if (has_console) {
        mano_console_bind_to_console(index, "CONOUT$", "w");
    } else {
        mano_console_discard_stream(index, "w");
    }
}
#endif

struct mano_console_host {
    bool attached;
};

mano_console_host_t *mano_console_host_create(void) {
    mano_console_host_t *console = calloc(1U, sizeof(mano_console_host_t));
    return console;
}

void mano_console_host_destroy(mano_console_host_t *console) { free(console); }

void mano_console_host_attach(mano_console_host_t *console) {
#ifdef _WIN32
    if (console == NULL) {
        return;
    }

    mano_console_state_t *state = mano_console_state_instance();
    state->shutdown_completed = CreateEventW(NULL, TRUE, FALSE, NULL);

    const bool has_console = AttachConsole(ATTACH_PARENT_PROCESS) != FALSE;

    if (has_console) {
        (void)SetConsoleOutputCP(CP_UTF8);
    }

    mano_console_bind_stream(STD_INPUT_HANDLE, has_console);
    mano_console_bind_stream(STD_OUTPUT_HANDLE, has_console);
    mano_console_bind_stream(STD_ERROR_HANDLE, has_console);
    (void)SetConsoleCtrlHandler(mano_console_handle_control_event, TRUE);
    console->attached = true;
#else
    (void)console;
#endif
}

bool mano_console_host_interrupted(const mano_console_host_t *console) {
#ifdef _WIN32
    (void)console;
    return atomic_load(&mano_console_state_instance()->exit_requested);
#else
    (void)console;
    return false;
#endif
}

void mano_console_host_finish_shutdown(const mano_console_host_t *console) {
#ifdef _WIN32
    (void)console;
    HANDLE completed = mano_console_state_instance()->shutdown_completed;

    if (completed != NULL) {
        (void)SetEvent(completed);
    }
#else
    (void)console;
#endif
}
