#include "manotete/apps/console_attach.h"

#include <atomic>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <string_view>

#define WIN32_LEAN_AND_MEAN
#include <SDL3/SDL.h>
#include <io.h>
#include <windows.h>

namespace manotete::apps::console {
namespace {
/* A closing terminal only waits this long for the process to end, so the
   shutdown has to fit inside it. */
constexpr DWORD shutdown_grace_milliseconds = 1500;

/* A dead CRT stream revives only when reopened by console device name; the
   names and modes are fixed and literal, so their views stay NUL-terminated. */
constexpr std::string_view console_input_device = "CONIN$";
constexpr std::string_view console_output_device = "CONOUT$";
constexpr std::string_view null_device = "NUL";
constexpr std::string_view read_mode = "r";
constexpr std::string_view write_mode = "w";

/** One stream's reopen pair; bundled so a call can never swap the device and
    the mode. */
struct reopen_target {
    std::string_view device;
    std::string_view mode;
};

/** The shutdown handshake between a closing terminal and the game loop. A
    terminal only waits a bounded grace for the process to end, and the two
    flags below are the process-wide state of that handshake, so they live in
    a state class reached through `instance` rather than as file-scope
    variables. */
class console_state {
  public:
    static console_state &instance() {
        static console_state state;
        return state;
    }

    /** False when an earlier control event already asked to quit. */
    bool request_exit() { return !exit_requested_.exchange(true); }

    bool interrupted() const { return exit_requested_.load(); }

    void create_shutdown_event() {
        shutdown_completed_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }

    /** Waits the grace period for the game loop to signal it is done. */
    void wait_shutdown() const {
        if (shutdown_completed_ != nullptr) {
            WaitForSingleObject(shutdown_completed_,
                                shutdown_grace_milliseconds);
        }
    }

    void signal_shutdown() const {
        if (shutdown_completed_ != nullptr) {
            SetEvent(shutdown_completed_);
        }
    }

  private:
    console_state() = default;

    std::atomic<bool> exit_requested_{false};
    HANDLE shutdown_completed_ = nullptr;
};

/** Control events arrive on the handler thread, so the quit goes through SDL's
    event queue; a pre-init push fails and `interrupted()` covers it. */
void request_exit() {
    if (!console_state::instance().request_exit()) {
        return;
    }

    SDL_Event quit_event{};
    quit_event.type = SDL_EVENT_QUIT;

    SDL_PushEvent(&quit_event);
}

BOOL WINAPI handle_control_event(DWORD type) {
    /* Returning TRUE stops the CRT's own SIGINT handler from ending the
       process. */
    switch (type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
        request_exit();
        return TRUE;

    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        request_exit();

        console_state::instance().wait_shutdown();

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

/** A shell redirect owns its stream; rebinding it to the console would throw
    away a `manotete > log.txt` the user asked for. */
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

/** Reopening by device name is the only way to revive a CRT stream that a
    windowed build started on a dead descriptor; SDL's handle follows it. */
void bind_to_console(DWORD index, const reopen_target &target) {
    FILE *stream = stream_of(index);
    FILE *reopened = nullptr;

    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
    if (freopen_s(&reopened, target.device.data(), target.mode.data(),
                  stream) != 0) {
        return;
    }

    const std::intptr_t os_handle = _get_osfhandle(_fileno(stream));

    if (os_handle == -1) {
        return;
    }

    /* The CRT reports the handle it bound to the stream as a plain integer, so
       only its bits travel back to the API; a bit_cast states that and avoids
       the integer-to-pointer cast that pessimizes optimization. */
    auto *const platform_handle =
        std::bit_cast<HANDLE>(static_cast<std::uintptr_t>(os_handle));

    SetStdHandle(index, platform_handle);
}

/** NUL makes stdio discard instead of failing every log line. */
void discard_stream(DWORD index, std::string_view mode) {
    FILE *reopened = nullptr;

    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
    (void)freopen_s(&reopened, null_device.data(), mode.data(),
                    stream_of(index));
}

void bind_stream(DWORD index, bool has_console) {
    if (redirected(index)) {
        return;
    }

    if (index == STD_INPUT_HANDLE) {
        if (has_console) {
            bind_to_console(
                index, {.device = console_input_device, .mode = read_mode});
        } else {
            discard_stream(index, read_mode);
        }

        return;
    }

    if (has_console) {
        bind_to_console(index,
                        {.device = console_output_device, .mode = write_mode});
    } else {
        discard_stream(index, write_mode);
    }
}
} // namespace

void attach() {
    console_state::instance().create_shutdown_event();

    const bool has_console = AttachConsole(ATTACH_PARENT_PROCESS) != FALSE;

    if (has_console) {
        SetConsoleOutputCP(CP_UTF8);
    }

    bind_stream(STD_INPUT_HANDLE, has_console);
    bind_stream(STD_OUTPUT_HANDLE, has_console);
    bind_stream(STD_ERROR_HANDLE, has_console);

    SetConsoleCtrlHandler(handle_control_event, TRUE);
}

bool interrupted() { return console_state::instance().interrupted(); }

void finish_shutdown() { console_state::instance().signal_shutdown(); }
} // namespace manotete::apps::console
