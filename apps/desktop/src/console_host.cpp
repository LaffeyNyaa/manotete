#include "manotete/apps/console_host.h"

#ifdef _WIN32
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string_view>

#define WIN32_LEAN_AND_MEAN
#include <SDL3/SDL.h>
#include <io.h>
#include <windows.h>
#else
#include <memory>
#endif

namespace manotete::apps {
#ifdef _WIN32
namespace {
// A closing terminal only waits this long for the process to end, so the
// shutdown has to fit inside it.
constexpr DWORD shutdown_grace_milliseconds = 1500;

// A dead CRT stream revives only when reopened by console device name;
// freopen_s reads its arguments as C strings, so these stay literals.
constexpr std::string_view console_input_device = "CONIN$";
constexpr std::string_view console_output_device = "CONOUT$";
constexpr std::string_view null_device = "NUL";
constexpr std::string_view read_mode = "r";
constexpr std::string_view write_mode = "w";
} // namespace

struct console_host::impl {
    static BOOL WINAPI handle_control_event(DWORD type) {
        return console_state::instance().on_control_event(type);
    }

    struct reopen_target {
        std::string_view device;
        std::string_view mode;
    };

    struct console_state {
        static console_state &instance() {
            static console_state state;
            return state;
        }

        bool request_exit() {
            if (exit_requested.exchange(true)) {
                return false;
            }

            SDL_Event quit_event{};
            quit_event.type = SDL_EVENT_QUIT;

            SDL_PushEvent(&quit_event);
            return true;
        }

        [[nodiscard]] bool interrupted() const { return exit_requested.load(); }

        void create_shutdown_event() {
            shutdown_completed = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        }

        void wait_shutdown() const {
            if (shutdown_completed != nullptr) {
                WaitForSingleObject(shutdown_completed,
                                    shutdown_grace_milliseconds);
            }
        }

        void signal_shutdown() const {
            if (shutdown_completed != nullptr) {
                SetEvent(shutdown_completed);
            }
        }

        BOOL on_control_event(DWORD type) {
            // Returning TRUE stops the CRT's own SIGINT handler from ending the
            // process.
            switch (type) {
            case CTRL_C_EVENT:
            case CTRL_BREAK_EVENT:
                request_exit();
                return TRUE;

            case CTRL_CLOSE_EVENT:
            case CTRL_LOGOFF_EVENT:
            case CTRL_SHUTDOWN_EVENT:
                request_exit();

                wait_shutdown();

                return TRUE;

            default:
                return FALSE;
            }
        }

        console_state() = default;

        std::atomic<bool> exit_requested{false};
        HANDLE shutdown_completed = nullptr;
    };

    console_state *state = &console_state::instance();

    [[nodiscard]] static DWORD stream_type(DWORD index) {
        const HANDLE handle = GetStdHandle(index);

        if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
            return FILE_TYPE_UNKNOWN;
        }

        return GetFileType(handle);
    }

    [[nodiscard]] static bool redirected(DWORD index) {
        const DWORD type = stream_type(index);
        return type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE;
    }

    [[nodiscard]] static FILE *stream_of(DWORD index) {
        if (index == STD_INPUT_HANDLE) {
            return stdin;
        }

        if (index == STD_OUTPUT_HANDLE) {
            return stdout;
        }

        return stderr;
    }

    static void bind_to_console(DWORD index, const reopen_target &target) {
        FILE *stream = stream_of(index);
        FILE *reopened = nullptr;

        // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage) -- literals
        if (freopen_s(&reopened, target.device.data(), target.mode.data(),
                      stream) != 0) {
            return;
        }

        const std::intptr_t os_handle = _get_osfhandle(_fileno(stream));

        if (os_handle == -1) {
            return;
        }

        // The CRT reports the handle it bound to the stream as a plain integer,
        // so only its bits travel back to the API; a bit_cast states that and
        // avoids the integer-to-pointer cast that pessimizes optimization.
        auto *const platform_handle =
            std::bit_cast<HANDLE>(static_cast<std::uintptr_t>(os_handle));

        SetStdHandle(index, platform_handle);
    }

    static void discard_stream(DWORD index, std::string_view mode) {
        FILE *reopened = nullptr;

        // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage) -- literals
        (void)freopen_s(&reopened, null_device.data(), mode.data(),
                        stream_of(index));
    }

    static void bind_stream(DWORD index, bool has_console) {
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
            bind_to_console(
                index, {.device = console_output_device, .mode = write_mode});
        } else {
            discard_stream(index, write_mode);
        }
    }

    void attach() const {
        state->create_shutdown_event();

        const bool has_console = AttachConsole(ATTACH_PARENT_PROCESS) != FALSE;

        if (has_console) {
            SetConsoleOutputCP(CP_UTF8);
        }

        bind_stream(STD_INPUT_HANDLE, has_console);
        bind_stream(STD_OUTPUT_HANDLE, has_console);
        bind_stream(STD_ERROR_HANDLE, has_console);

        SetConsoleCtrlHandler(handle_control_event, TRUE);
    }
};
#else
struct console_host::impl {};
#endif

console_host::console_host() : impl_(std::make_unique<impl>()) {}

console_host::~console_host() = default;

void console_host::attach() {
#ifdef _WIN32
    impl_->attach();
#endif
}

bool console_host::interrupted() const {
#ifdef _WIN32
    return impl_->state->interrupted();
#else
    return false;
#endif
}

void console_host::finish_shutdown() const {
#ifdef _WIN32
    impl_->state->signal_shutdown();
#endif
}
} // namespace manotete::apps
