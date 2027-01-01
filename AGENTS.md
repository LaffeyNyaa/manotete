# Project

`Manotete` — a multiplayer online visual novel game written in C17.

- `docs/` is authoritative for every feature, logic and UI detail; `AGENTS.md` is only the rule index. Consult the relevant document before changing behavior and keep it in sync with the code.
- `README.md` and `README_ZH.md` are the English and Chinese README, cross-linked at the top; update both together.
- Name Markdown documents in SCREAMING_SNAKE_CASE, e.g. `GAME_CONCEPT.md` and `README_ZH.md`.
- Manotete itself is licensed under AGPL-3.0-or-later; see `LICENSE.txt`.

# Coding conventions

- Write comments in English. Comment only where it adds information (a reason, a pitfall, an invariant), never to restate the code.
- Doc comments use Doxygen `///` form and live only above declarations in headers; a `.c` file keeps only ordinary `//` comments.
- Follow functional programming: free functions are pure computations only. They take no pointer to a mutable object, keep no mutable global state and perform no I/O. Changing an object happens through that object's own functions.
- Extract shared logic instead of duplicating it; keep every source file under roughly 800 lines and split oversized files by responsibility.
- Prefer composition over inheritance; model each stateful responsibility as a value with its own type.
- Build the UI in immediate mode only: every frame a screen recomputes its layout, draws its widgets and consumes its input; no retained widget trees or scene graphs. Shared widgets and row/popup abstractions live in `engine/ui` and `game/ui`; never copy-paste widget code between screens. See `docs/UI_TOOLKIT.md`.
- Keep `AGENTS.md` and related docs concise: key information only, no technical details.

# C language rules

- Follow C17. Prefer the C standard library; avoid non-standard implementations, POSIX extensions and compiler extensions.
- Use C11 `<threads.h>` for project-owned threading and synchronization; MSVC supports `<threads.h>` too, so no compatibility shim is needed. Use SDL3 thread/sync APIs only when the logic is coupled with SDL callbacks, audio streams, I/O streams or file dialogs.
- Write C, not C++ translated: do not simulate C++ standard library types (no borrowed-slice type, no owning text/array/map/buffer class, no tagged "any" argument type, no iterator or member-style API) and clean up C++ leftovers. Represent data the way C does.
- `typedef` every struct and enum; type names are `snake_case` ending in `_t`. Define types anonymously: write `typedef struct { ... } mano_foo_t;` with no tag name; only the final type name is written. Two exceptions keep the tag: opaque handles use the forward-declaration form `typedef struct mano_image mano_image_t;` (tag without `_t`, never a pointer typedef, no `handle` in the name) with the tagged definition in the implementing `.c`; self-referential types keep the tag so members can point to themselves. Functions, parameters and local variables are `snake_case`; `const` globals, macro constants and enumerators are `SCREAMING_SNAKE_CASE` prefixed with `MANO_`.
- Macros, functions and types carry the `mano_` prefix, optionally with a semantic qualifier to disambiguate domains, e.g. `mano_glossary_term_t` vs `mano_term_t`. Local variables and `static` variables inside `.c` files need no prefix. Functions that specifically operate on a type use the `mano_<type name without _t>_` prefix, e.g. `mano_image_t` → `mano_image_create`, and with a qualifier `mano_audio_mixer_t` → `mano_audio_mixer_create`.
- Numeric literal suffixes are uppercase, e.g. `1.5F`, `0U`, `1ULL`.
- Include project headers as `#include "<project>/<module>/<submodule if any>/<header>.h"`.
- Header guards use `#ifndef`/`#define`/`#endif`: the include path uppercased with every non-alphanumeric character replaced by `_`, prefixed with `MANO_` and suffixed with `_H`, e.g. `manotete/engine/core/log.h` becomes `MANO_ENGINE_CORE_LOG_H`; write the closing `#endif // MANO_ENGINE_CORE_LOG_H`. Never use `#pragma once`.
- `.h` headers live only under each module's `include` directory; `.c` sources live under `src`; never put headers under `src`. Headers hold declarations only: never define a function in a header.
- A header carries at most one struct, unless aggregate PODs share a `*_types.h`; a value type's result type (`<value type without _t>_result_t`) may share its header. Forward declarations needed by a header's own prototypes do not count as that header's type.
- Only aggregate POD types carry public fields. Every struct with operations on it is an opaque handle implemented as an opaque pointer: the header forward-declares it as a struct (`typedef struct mano_image mano_image_t;`, tag without `_t`, never a pointer typedef and no `handle` in the name), and only its own functions in its `.c` file define, allocate, mutate and release it. One `.h`/`.c` pair corresponds to one opaque handle type; shared aggregate PODs may share a header and source file.
- Allocate dynamically whenever a size cannot be decided at compile time; allocate on the stack only for values whose size is known at compile time. Memory is managed explicitly: every allocating function states ownership, and all paths release what they allocate.
- Errors use one shared enum, `mano_status_t`; there is no global error state. Never return `bool` to report whether an operation succeeded: a fallible function with no result returns `mano_status_t` directly, and one with a result returns a result struct named `<value type without _t>_result_t` with the `mano_` prefix (`mano_text_result_t`, `mano_bytes_result_t`, `mano_clip_result_t`), holding the enum as `status` first and then the value; never repeat `_t` inside `_result_t`. Operations that cannot fail return `void`; pure predicates (`is_`, `has_`, `contains`) and consumption/control-flow semantics keep `bool`.
- Represent data the C way: borrowed text is adjacent `(const char *text, size_t size)`, borrowed bytes are `(const uint8_t *data, size_t size)`, text is NUL-terminated, and variable-length text or bytes returned by a function are allocated by the callee with `malloc` and freed by the caller. A collection is a plain struct with `items`, `count` and `capacity` declared where it is used; JSON is a cJSON-style linked chain of POD nodes; templates use printf conversions with a literal `%` written `%%`.
- Avoid mutable process-wide state in bare file-scope static variables; reach it through the owning object's accessor.
- File-local helper types and functions live in the `.c` that owns them and stay private there; shared helpers get their own header named by responsibility. A helper used by one source file stays inside that file; never write `_impl` or `_internal` in a name.
- Except for a `self`-style pointer to the object being operated on and function pointers, every pointer-typed function parameter is `const`-qualified.
- The MSVC build defines `_CRT_SECURE_NO_WARNINGS` project-wide through `mano_configure_target` in `cmake/Compiler.cmake`.
- Indent C with four spaces per level; JSON with two.

# Build & test

- `scripts` holds thin CMake entry points (`scripts/Build.cmake`, `scripts/Format.cmake`) whose implementations live in `scripts/build/` as `.cmake` files; `tools/CMakeLists.txt` is the top-level aggregation entry for the C developer tools, with `tools/format` and `tools/embed` each an independent subdirectory holding its own `src` and `include`. Keep the entry commands unchanged.
- Build with `cmake -P scripts/Build.cmake -- [--msvc|--clang|--gcc|--android] [--debug|--release|--minsizerel] [--inference] [--no-tests]`; environment variables are already configured, the scripts never set a proxy, and ctest runs automatically afterwards unless `--no-tests` is passed. The script first builds the host tools in `build/tools` with the host compiler in Release configuration and passes the embed tools to the main build.
- CMake supports GCC, Clang and MSVC with LTO and all recommended warnings, covering all project code with no blanket suppression. Targets are `mano_core`, `mano_engine`, `mano_game`, `mano_inference` (controlled by `MANO_BUILD_INFERENCE`) and `mano_tests` (`MANO_BUILD_TESTS`, off for Android); `MANO_DIST_DIR` sets the dist output. List new sources in `cmake/Sources.cmake`. Add a new target through `mano_configure_target` in `cmake/Compiler.cmake` and never weaken its hardening flags.
- List source files explicitly in CMake; never use `file(GLOB)` to collect build inputs.
- Tests use plain C with CTest only (no test framework) in `tests/src`: one executable with lightweight assertion macros, each case selected by a command-line argument and registered with `add_test`. Tests cover only pure logic (no GPU, window or network I/O) and never rely on process-fresh global state. Shared test helpers: headers in `tests/include`, implementations in `tests/src`. A green suite does not prove the inference library builds: also build with `--inference` after touching it.
- Dependencies link statically through `x64-windows-static-md` on Windows and `cmake/triplets/x64-linux-static.cmake` on Linux, dynamically on Android through `cmake/triplets/arm64-android.cmake`; `mano_inference` is the only runtime library shipped on desktop. Enable only the features each dependency needs through `cmake/overlay-ports`. Hand-write capabilities the standard library can cover (JSON, logging, hashing, base64, UTF-8, formatting, threads, resampling, the reliable UDP stack) before adding a dependency; use vendored single-header libraries in `third_party` (stb, dr_mp3) when a hand-written implementation is impractical, and reserve vcpkg for libraries that should never be hand-written (SDL3, curl+TLS, FreeType, libvorbis, libwebp, zlib, shader tools). Every library the code calls is a required system dependency; the project-owned C library in `engine/core` supplies JSON, logging, hashing, base64, UTF-8, formatting and threads.
- Everything needed to run goes to `dist` inside the build directory (executable and, when inference is enabled, `mano_inference.dll` and `models`); run straight from `dist`. The default native build excludes inference; `--inference` builds the shared library and downloads the missing translation model into gitignored `assets/models`, then syncs it into `dist/models`.
- The version number is written once in the CMake `project` declaration and injected as `MANO_PROJECT_VERSION`; sync Android `versionName` and increment `versionCode` in `apps/android/app/build.gradle.kts` on a bump.
- Third-party license texts live verbatim in `licenses/<component>.txt`, copyrights and URLs in `THIRD_PARTY_NOTICES.md`, brief acknowledgements in `CREDITS.md`, and the AGPL written offer in `SOURCE_OFFER.md`; binaries embed only the texts of components shipping inside them. Update all four together when adding or removing dependencies, swapping models or changing `third_party`.
- Format with `cmake -P scripts/Format.cmake`, no arguments: it builds the format tool under `build/tools` in Release configuration with the host compiler and runs it. The tool schedules clang-format for C, cmake-format, `npx --yes prettier` for JSON/Markdown/YAML, applies the project's blank-line rules (shaders use the C rules) and guarantees one trailing newline. A missing tool is a hard error.

# Modules & docs index

- `engine` — base functionality lands here first, then the game calls it. `engine online` never exposes inference types and `engine core` never depends on `engine online`; the engine never names a game concept. See `docs/GAME_CONCEPT.md`, `docs/RENDERING.md`, `docs/UI_TOOLKIT.md`, `docs/THEME_AND_CARDS.md`, `docs/INFERENCE.md`.
- `game` — game-specific code. The play screen draws from one shared room model fed by the live session or a recording playback, reached only through `play driver`. See `docs/SCREENS.md`, `docs/GAME_CONCEPT.md`, `docs/LOBBY.md`, `docs/ITEMS.md`, `docs/PLAY_SCRIPT.md`, `docs/RECORDING.md`.
- `inference` — independent C ABI shared library (`inference/include/manotete/inference/api.h`), dynamically loaded by the engine. See `docs/INFERENCE.md`.
- `apps` — per-platform entry points; the desktop one also runs headless `--import` and `--map` modes. See `docs/COMMAND_LINE.md`, `docs/WINDOWS_CONSOLE.md`.
- `third_party` — upstream files verbatim, never modified.
- Other topics: language and localization in `docs/LANGUAGE.md`, bots in `docs/BOT_PROMPTS.md`, release and Docker in `docs/RELEASE.md`.

# Platform & release

- Windows ships one windowed executable that never opens a console; terminal control handlers stay in `apps`. See `docs/WINDOWS_CONSOLE.md`.
- Android builds arm64-v8a with 16 KB page alignment, dynamic dependencies, data preserved on uninstall, and never builds inference or packages `assets/models`. See `docs/RELEASE.md`.
- `.github/workflows/release.yml` publishes on a `v<version>` tag matching the CMake version; `docker/` holds the self-building server image. See `docs/RELEASE.md`.
