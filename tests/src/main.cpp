#include <algorithm>
#include <array>
#include <cstdlib>
#include <exception>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>
#include <catch2/catch_session.hpp>

namespace {
/// The C runtime call whose result `std::getenv` (and so `read_env`) observes;
/// SDL's own env setter writes through its cached environment instead.
/// @throws std::bad_alloc when allocating state or buffers.
#ifdef _WIN32
void set_log_env(std::string_view value) {
    // `main` is the only thread at this point, so the env mutation is safe and
    // never races a reader.
    _putenv_s("MANOTETE_LOG_DIR", std::string(value).c_str());
}
#else
void set_log_env(std::string_view value) {
    setenv("MANOTETE_LOG_DIR", std::string(value).c_str(), 1);
}
#endif

/// The suite shares the engine's log module, whose launch-time prune would
/// otherwise delete the player's real log files while the tests run; point the
/// whole run at a folder under the test binary itself instead. The path is
/// built on the stack because this runs before any failure can be reported.
/// @throws std::bad_alloc when allocating, formatting or logging.
void isolate_log_directory() {
    const char *raw_base = SDL_GetBasePath();

    if (raw_base == nullptr) {
        return;
    }

    constexpr std::string_view suffix = "logs";
    const std::string_view base{raw_base};
    std::array<char, 4096> directory{};

    if (base.size() + suffix.size() + 1 > directory.size()) {
        return;
    }

    auto out = std::ranges::copy(base, directory.begin()).out;

    out = std::ranges::copy(suffix, out).out;
    *out = '\0';
    set_log_env(directory.data());
}
} // namespace

int main(int argc, char **argv) {
    // Catch2's bundled main reports catastrophic setup failures itself and
    // never lets them escape the process; this replacement keeps that
    // exit-status contract, and the fatal path neither logs nor allocates
    // because those are the very facilities that may have failed.
    try {
        isolate_log_directory();
        return Catch::Session().run(argc, argv);
    } catch (const std::exception &) {
        return -1;
    } catch (...) {
        return -2;
    }
}
