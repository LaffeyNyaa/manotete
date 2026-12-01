#include "console_attach.h"

#include <atomic>
#include <cstdio>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <io.h>

#include <SDL3/SDL.h>

namespace mano::apps::console {
namespace {

/* A closing terminal waits only this long for the game to finish before the
   system ends the process, so the shutdown below has to fit inside it. */
constexpr DWORD shutdown_grace_milliseconds = 1500;

std::atomic<bool> exit_requested{false};
HANDLE shutdown_completed = nullptr;

/** Asks the run loop to quit through its event queue: the terminal reports
    Ctrl+C on a handler thread while the window loop only stops from the main
    thread. Before SDL initializes its event queue the push fails, and that
    gap is what interrupted() covers. */
void request_exit() {
    if (exit_requested.exchange(true)) {
        return;
    }

    SDL_Event quit_event{};
    quit_event.type = SDL_EVENT_QUIT;

    SDL_PushEvent(&quit_event);
}

BOOL WINAPI handle_control_event(DWORD type) {
    switch (type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
        request_exit();
        return TRUE;

    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        request_exit();

        if (shutdown_completed != nullptr) {
            WaitForSingleObject(shutdown_completed,
                                shutdown_grace_milliseconds);
        }

        return TRUE;

    default:
        return FALSE;
    }
}

DWORD stream_type(DWORD index) {
    const HANDLE handle = GetStdHandle(index);

    if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
        return FILE_TYPE_UNKNOWN;
    }

    return GetFileType(handle);
}

/** A shell redirect owns its stream: overwriting it with the console would
   throw away a `manotete > log.txt` the user asked for. */
bool redirected(DWORD index) {
    const DWORD type = stream_type(index);

    return type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE;
}

FILE *stream_of(DWORD index) {
    if (index == STD_INPUT_HANDLE) {
        return stdin;
    }

    if (index == STD_OUTPUT_HANDLE) {
        return stdout;
    }

    return stderr;
}

/** Reopens one stream on the console and hands the same OS handle to the Win32
    side, so SDL's own logger and the logging module agree on one output. A
    windowed build starts with no std handles at all, which leaves its CRT
    streams on dead descriptors, so only reopening by device name can revive
    one. */
void bind_to_console(DWORD index, const char *device, const char *mode) {
    FILE *stream = stream_of(index);
    FILE *reopened = nullptr;

    if (freopen_s(&reopened, device, mode, stream) != 0) {
        return;
    }

    const intptr_t os_handle = _get_osfhandle(_fileno(stream));

    if (os_handle != -1) {
        SetStdHandle(index, reinterpret_cast<HANDLE>(os_handle));
    }
}

/** Left alone, a dead stream keeps failing on every log line; pointing it at
   the null device makes stdio simply discard the output instead. */
void discard_stream(DWORD index, const char *mode) {
    FILE *reopened = nullptr;

    freopen_s(&reopened, "NUL", mode, stream_of(index));
}

void bind_stream(DWORD index, bool has_console) {
    if (redirected(index)) {
        return;
    }

    if (index == STD_INPUT_HANDLE) {
        if (has_console) {
            bind_to_console(index, "CONIN$", "r");
        } else {
            discard_stream(index, "r");
        }

        return;
    }

    if (has_console) {
        bind_to_console(index, "CONOUT$", "w");
    } else {
        discard_stream(index, "w");
    }
}

} // namespace

void attach() {
    shutdown_completed = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    const bool has_console = AttachConsole(ATTACH_PARENT_PROCESS) != FALSE;

    if (has_console) {
        SetConsoleOutputCP(CP_UTF8);
    }

    bind_stream(STD_INPUT_HANDLE, has_console);
    bind_stream(STD_OUTPUT_HANDLE, has_console);
    bind_stream(STD_ERROR_HANDLE, has_console);

    SetConsoleCtrlHandler(handle_control_event, TRUE);
}

bool interrupted() { return exit_requested.load(); }

void finish_shutdown() {
    if (shutdown_completed != nullptr) {
        SetEvent(shutdown_completed);
    }
}

} // namespace mano::apps::console
