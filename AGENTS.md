# Project

`Manotete` — a multiplayer online visual novel game written in C++.

- Before changing any game feature, logic or UI, consult the relevant document under `docs/`: it describes how that part works and must be kept in sync with the code.
- `README.md` and `README_ZH.md` are the English and Chinese README, cross-linked at the top; update both together.
- Name Markdown documents in SCREAMING_SNAKE_CASE, e.g. `GAME_CONCEPT.md` and `README_ZH.md`.
- Manotete itself is licensed under AGPL-3.0-or-later; see `LICENSE.txt`.

# Coding conventions

- Public classes, structs, functions and variables get a brief English Doxygen doc comment only where it helps: it explains why the thing exists or when to use it, never restating what the code does.
- No comments anywhere other than doc comments, except a non-doc comment in English may be preserved when it records a pitfall or hard-won lesson.
- In C++ code, a doc comment is written with the `///` form in Doxygen style with @param, @return and @throws tags where applicable, and sits only above a declaration; an ordinary comment is always `//`, including the pitfall notes and the closing `#endif` comment. The `/** */` block form is no longer used: existing ones migrate to `///`. Exception contracts are extra information: a function that may throw must state @throws with the exception type or category, judging conservatively — an explicit throw or a call to a standard-library or third-party API that may throw (e.g. std::filesystem, nlohmann::json, std::stoi, allocation) counts as potentially throwing.
- Extract shared logic instead of duplicating it; keep a single source file under roughly 800 lines (except pure data tables) and judge a file by its longest function as well as by its lines, because the formatter separates every statement.
- Never hold a mutable process-wide value in a bare file-scope static variable: give it a small state class reached through a static instance function, and keep process-wide mutable state out of free functions.
- Free functions are pure computations only: they take no non-const reference or pointer to a mutable object, hold no mutable global state, and perform no I/O.
- To change an object, call one of its own member functions; every function that mutates state or performs I/O belongs to the state's class, never to file scope.
- Wrap stateful responsibilities in classes; put each non-POD class in its own .h/.cpp pair named after that class, and split an oversized class by composing or inheriting smaller classes rather than by moving its logic back to free functions.
- Design public interfaces around behaviour with narrow member functions; use inheritance only for a genuine is-a relationship and prefer composition otherwise.
- Keep `AGENTS.md` concise: key information only, no technical details.
- Follow `C++20` and use modern C++ syntax wherever possible, but not modules.
- Never write `inline` on a function and never write a `constexpr` function; `inline constexpr` on a constant is the only allowed `inline`. Declare a compile-time constant as `constexpr` rather than `const`, and keep `const` only where the initialiser is not a constant expression. A header defines its compile-time constants as `inline constexpr`, a source file keeps its own in an anonymous namespace, and a constant shared by several translation units stays `extern const` in the header with a `constexpr` definition in its source file. A header otherwise keeps only declarations.
- A compile-time string constant is a `constexpr std::string_view`, never a `const char *`; an interface that only carries text takes and returns `std::string_view`, and a C API that needs a C string gets `.data()` at the call site.
- Pass a borrowed byte buffer as `core::byte_span` or `const_byte_span`; a value that owns its bytes — a digest, a colour, a network field — stays a `std::array`, and an absent value is `std::optional`, never a magic sentinel index.
- snake_case for classes, structs, enum classes, functions, variables and template parameters (including type, non-type and template-template parameters, with no single-letter uppercase exception).
- snake_case also for variables qualified with const.
- PascalCase for enumerators.
- Namespace form `<project>::<module>::<submodule if any>`, e.g. `manotete::engine`.
- Include headers in this order, with a blank line between each group: the current source file's own header, standard library headers, third-party headers, and every other project header — from other modules or this one — as a single group.
- Include the header that defines each standard-library name you use; never rely on transitive includes, which build on one toolchain and fail on another.
- Guard every header with `#ifndef`/`#define`/`#endif`: the macro is the header's include path uppercased with every non-alphanumeric character replaced by `_` and a trailing `_H` from the `.h` extension, e.g. `manotete/engine/core/log.h` becomes `MANOTETE_ENGINE_CORE_LOG_H`; write the closing `#endif // MANOTETE_ENGINE_CORE_LOG_H` with that trailing comment.
- `.h` for headers, `.cpp` for sources.
- Headers go in `include`, sources in `src`.
- Wrap third-party headers in angle brackets.
- Always include project headers as `#include "<project>/<module>/<submodule if any>/<header>.h"`; only a header beside its own source under `src` is included as `#include "<header>.h"`.
- A POD is always a struct with public members; a stateful type with behaviour or invariants is a class with private data and member functions, and only its member functions mutate it.
- A source file defines no type except its own class's `impl`, so every other type lives in a header: a POD or enum in the module's `<name>_types.h` (several may share it), and a helper with behaviour in its own .h/.cpp pair or, when the file already owns an `impl`, nested inside that `impl`.
- Bundle two or more adjacent same-typed function parameters into a named POD argument, so a swapped call can never compile; only a signature pinned by an external C ABI may stay unpacked, with a `NOLINTNEXTLINE` naming the check it suppresses.
- One .h/.cpp pair corresponds to one non-POD class, named after that class; multiple PODs may share a header and source file, and a module header of pure free functions and PODs keeps the module name.
- Class headers expose no private details. Use single-TU Pimpl uniformly: the `impl` struct is defined in exactly one source file, and no `::impl` type appears in the header.
- When a class implementation spans several source files, split it into internal classes, each in its own .h/.cpp pair; never revert to a POD state struct plus mutating free functions.
- Internal types shared across source files get their own header by responsibility. Do not stuff them into an existing header, and do not use `_impl.h` naming.
- Treat the `impl` struct as an internal data block: its members take no trailing underscore. Underscores are only for private class members.
- Enable exceptions, use them, and guarantee exception safety.
- Read and write fixed-length network fields through `net::wire_text` and `net::wire_copy`; never copy raw char arrays directly.
- Turn an integer handle back into a pointer with `std::bit_cast`, never `reinterpret_cast` or a C-style cast.
- Reuse the shared helper instead of writing another copy: `core::bytes`, `core::hash`, `core::utf8`, `i18n::format`, `platform::file`, `platform::read_env`, `media::wav`, the `ui` types, `ui::widget_detail`'s text-editing layer, text and theme helpers, and the recording library's scan helpers.
- Never detach a thread: one-off background work registers in `engine::core::background_task_set`, whose owner reaps finished workers and joins the rest at teardown.
- Private variable names take a trailing underscore.
- Declare a member whose name equals its type with the elaborated specifier (`struct map map;`); GCC rejects the bare form.
- Indent C++ with four spaces per level; JSON with two.

# Modules

- `engine` directory — base functionality lands here first, then the game calls it. `engine::online` never exposes inference types and `engine::core` never depends on `engine::online`; shared types belong in `core`. The engine never names a game concept: the settings schema lives in `game::core`, and `engine::media::audio` runs the audible rule installed with `audio::set_rule` while the scene, floor and carry-distance logic lives in the game's shared room model.
- `game` directory — game-specific code. The play screen draws from a shared room model fed either by the live network session or by a recording playback, so keep new room state and play rules in that shared model rather than in the session. A player joins the room by entering character selection, one list decides who is in it, and a room admits remote players only once the host has entered it; both the protocol version and the game version must match to join; the admission, joining and player-list rules live in `docs/LOBBY.md`. The join screen keeps a saved server list probed by a lightweight query. Global music is host-authoritative: the host's server holds the playlist position and publishes only the index, never a playback position, and a scene's own music still wins while it plays. Downloaded resources live only in the machine's content-addressed cache, never in its `characters` or `maps` library folders.
- Items are admin-created and held only in the server's memory: an image, name, description and location on a scene, a unique role or one identified player. Item actions are server-authoritative, item outcomes are speakerless room system lines, and the backpack shows only the local character's share. Every item picture is drawn as the bare image, and a search cools down for `5` seconds per player. See `docs/ITEMS.md`.
- Characters, maps and scripts store under their display name: the name is the id and the folder name, so renaming cascades to folders, files, references and remote identities; legacy folders migrate automatically on launch.
- A script embeds a snapshot of its cast and bound map: editing and playback resolve it snapshot-first with the library as fallback, saving merges the library in but never drops entries the library lost, and a script package imports into the script's own folder only, never the library (see `docs/SCREENS.md` and `docs/PLAY_SCRIPT.md`).
- `game/recording` — session recording, its self-contained packages, the replay playback, and the recording manager's library; the layout, limits and menu-background rules live in `docs/RECORDING.md`. Anything that touches recorded media, the journal, package I/O, playback loading or seeking belongs on a worker thread. Recordings under three minutes are pruned on launch and on returning to the menu, before the menu becomes visible, never while in use or still finalizing. Several instances may share one recordings folder: an activity lock marks what another instance is writing or reading, a blocked deletion moves the directory to a trash instead of half-removing it, and a new directory name is claimed atomically (see `docs/RECORDING.md`).
- `game/src/net` — the host's server and the clients. A serving room must stay within a small resident footprint: stream a resource from its cached file instead of buffering the whole file, bound each peer's outbound queue and the shared partial-upload buffers, and keep the five-minute `Server memory` log line meaningful; the sync mechanics live in `docs/SCREENS.md`. The play-script window serves every logged-in admin: any admin can pack a script from their own library into a self-contained room snapshot whose files the host's server catalogs and resolves, and the server owns playback timing, so clients only draw the lines it broadcasts; see `docs/PLAY_SCRIPT.md`. The play screen reaches its source only through `play::driver`, so a capability added there must be forwarded by the network adapter as well as implemented by the session; a missing forward silently falls back to the base default.
- `apps` directory — per-platform entry points; the desktop one also runs the headless `--import` and `--map` modes (see `docs/COMMAND_LINE.md`).
- `inference` directory — shipped as a dynamic library; the game enables inference based on whether the library and the model file are present.
- `third_party` directory — upstream files verbatim, never modified.

# Build

- `scripts` holds the build, format and lint scripts plus any other tooling; `cmake` holds build helper modules. Each script is a thin entry point (`scripts/build.py`, `scripts/format.py`, `scripts/lint.py`) whose implementation lives in the matching `scripts/build/`, `scripts/format/` and `scripts/lint/` packages, with shared helpers in `scripts/common`; keep the entry commands unchanged.
- Build with the single script `python scripts/build.py [--msvc|--clang|--gcc|--android] [--debug|--release|--minsizerel] [--inference] [--no-tests]`; all environment variables are expected to be configured already, and the scripts never set a proxy: vcpkg and curl read `HTTP_PROXY`/`HTTPS_PROXY`, while Gradle reads `~/.gradle/gradle.properties`. ctest runs automatically afterwards unless `--no-tests` is passed.
- CMake must support GCC, Clang and MSVC with LTO and all recommended warnings, covering all project code with no blanket suppression. It lists every source file explicitly: register new files in the matching `MANOTETE_*_SOURCES`, and platform-specific files only in that platform's branch.
- Tests use Catch2 v3 in `tests/src` and cover only pure logic of the three modules (no GPU, window or network I/O). The whole suite runs as one process, so no case may rely on process-fresh global state; keep mutable counters and ids in the owning object instead of a process-wide static. `MANOTETE_BUILD_TESTS` defaults on and is off for Android. Shared test helpers: headers in `tests/include`, implementations in `tests/src`. One `TEST_CASE` per tested unit with `SECTION`s for the individual behaviours; keep a test file near 120 lines and assert only the behaviour that matters. The suite compiles only part of `inference/src`, so a green suite never proves the inference library builds: build with `--inference` as well after touching it.
- Dependencies link statically on Windows through `x64-windows-static-md` and on Linux through the project triplet `x64-linux-static` in `cmake/triplets`, and `manotete_inference.dll` is the only runtime library shipped with the game. Enable only the features each dependency needs and disable everything else: SDL3 builds through the overlay port `cmake/overlay-ports/sdl3` with rendering, gpu, joystick, haptics, HIDAPI, sensors, power, camera, tray and DirectX disabled plus the offscreen and dummy video backends and the disk and dummy audio drivers, while OpenGL support must stay and the static build adds patches that drop SDL's dynamic API forwarding layer and cut its internal references to the disabled subsystems; curl and freetype build through their own overlay ports with their unused protocols, features and font modules disabled.
- Everything needed to run goes to `dist` inside the build directory (e.g. `build/clang-debug/dist`): executable, and, when inference is enabled, `manotete_inference.dll` and `models`. Run the program straight from `dist`. The default native build excludes inference: no dll and no models. `python scripts/build.py --inference` builds the dll and downloads the missing translation model from HuggingFace into the gitignored `assets/models`, then syncs it into `dist/models` after the build.
- The version number is written once, in the CMake `project` declaration, and injected at build time as `MANOTETE_PROJECT_VERSION`; the UI display, the asset-extraction check and the online handshake's full-string comparison read it. Android's `versionCode` and `versionName` are maintained by Gradle itself in `apps/android/app/build.gradle`, so a version bump must also sync `versionName` and increment `versionCode` there by hand.
- Third-party license texts live in `licenses/<component>.txt`, one complete upstream file per component as the resolved version publishes it, never shared, trimmed or re-wrapped (a component whose upstream license really is several files joins them in upstream order, byte for byte); per-component copyright statements, versions and source URLs go in `THIRD_PARTY_NOTICES.md`, brief acknowledgements in `CREDITS.md`, and the AGPL written offer in `SOURCE_OFFER.md`, which the About screen shows as its own `Source Offer` row. No package ships separate license files: each binary compiles into its About screen only the texts of the components that actually ship inside it on its platform — never a build-time tool's or the test framework's — stored deflate-compressed and inflated unchanged, so a shown text stays byte for byte with upstream, and each release publishes the complete source of the same tag. Update all four together when adding or removing dependencies, swapping models, or changing `third_party`.
- Format with the single script `python scripts/format.py`, no arguments: clang-format for C/C++, cmake-format for CMake, black for Python, `npx --yes prettier` for JSON/Markdown/YAML. Shaders (`.vert`, `.frag`, `.comp`) get no external formatter. The last step guarantees every text file ends with one newline, and a missing `npx`, clang-format, cmake-format or black is a hard error.
- Lint with the single script `python scripts/lint.py [build-dir] [--paths GLOB...] [--all] [-j N]`: clang-tidy runs over the newest build database with the checks from the root `.clang-tidy`, shows only findings in the project's own source roots and prints nothing when clean, and reuses a unit's cached result unless its source, its exact include set, its compile command, the configuration or the clang-tidy version changed. `performance-*` and `readability-*` are on, with `readability-magic-numbers` and `readability-identifier-length` deliberately off so inline numbers and short local names stay the house style, and the cognitive-complexity threshold ignores macros. A finding is always fixed in the code, never by editing `.clang-tidy` or adding a suppression; the only allowed suppression is the `NOLINTNEXTLINE` at a C-ABI boundary that an external contract pins. Every buildable configuration's translation units, the inference library included, must pass lint over its own build database, not just the default one.
- Every statement-bearing format runs the same multiline-statement rule: one blank line above and below a wrapped statement or a control block such as `if`/`foreach`. A bare `{` scope block with no keyword counts as a multiline statement too. No blank line when it sits at the start or end of the enclosing level, and extra blank lines at the start or end of a control block are removed. Definition bodies (function, class, namespace, `function`/`macro`, `def`/`class`) take no blank line at their edges: the blank pass never adds one, and `WrapNamespaceBodyWithEmptyLines: Never` strips a namespace body's. Blank lines only land between statements, never inside the continuation of one statement, except that a blank line inside a braced data list (`= {`, `return {`, `co_return {`, `>{`, a braced value glued to its name, or a braced list in an argument) stays as written only between two one-line elements; the script deletes every other blank line there — at a list's or a multiline element's edges and inside a multiline element — and adds none of its own, while a lambda or control body written into such a list keeps ordinary statement spacing. A function or control block whose body holds at most three one-line statements keeps no blank line between them. Pure data containers (JSON, Markdown, YAML) do not get the rule. Shaders follow the C/C++ rule.

## Android

- Fixed to arm64-v8a, minimum API 21, target API 37, package `com.laffeynyaa.manotete`. Every shared library links with 16 KB page alignment, the Play Store requirement for apps targeting API 35+. The signing key comes from `ANDROID_KEYSTORE_PATH` and `ANDROID_KEYSTORE_PASSWORD`, alias `manotete`.
- Always runs fullscreen, immersive and drawing behind the status bar and display cutout, enabled before the startup loading screen so the surface is never inset.
- A custom vcpkg triplet links dependencies dynamically; a TLS library comes with the APK's libcurl too (Mbed TLS on Android, OpenSSL on Linux), and each binary compiles only the license texts of the components that ship inside it, so the APK carries the TLS text it links and the About screen shows exactly those.
- The APK packs no separate license files: the About screen shows the embedded texts, and the complete source ships with the distribution.
- Never builds the inference module and never packages `assets/models`; combining `--android` with `--inference` is an error. First launch extracts the APK's assets into the app's private directory and then reads them as ordinary files, re-extracting automatically when the version changes.
- Uninstalling keeps the app's data: `hasFragileUserData` offers the system uninstall dialog's keep-data toggle on Android 10+, and the Auto Backup / device-transfer rules include every user-data domain in both resource XMLs. Reinstalling must use the same signing key, and system settings is the only uninstall path that can keep data.
- SDL's official Java layer lives verbatim in `third_party/sdl3/android/java`, pointed back to by the app module's Gradle `sourceSets`.

# Release

- `.github/workflows/release.yml` runs only on a `v<version>` tag that equals the CMake project version: it builds Windows (Clang), Linux and the signed Android APK without inference or models, publishes the GitHub Release, and pushes the headless server image `ghcr.io/laffeynyaa/manotete` for `linux/amd64`. The secret setup and the container usage live in `docs/RELEASE.md`. No package carries license files: each build's About screen shows the texts of the components that ship inside it, and the written source offer in `SOURCE_OFFER.md` directs to the repository for the corresponding source.
- The Android job signs with the keystore from the `ANDROID_KEYSTORE_BASE64` and `ANDROID_KEYSTORE_PASSWORD` repository secrets; alias `manotete`, key password equal to the store password.
- `docker/` holds the self-building server image; `docker-compose.yml`, `.env.example` and the runtime `data`, `maps` and `characters` folders sit at the repository root: the entrypoint rewrites `settings.json` from the environment, imports map and character packages from `/maps` and `/characters`, replacing an imported copy only when the package contents changed, and then serves `--map`. It also exposes the computer-player provider, model and key (`MANOTETE_BOTS*`) and warns when an enabled stage or the bots have no key, or when bots are on without an admin password.

# Rendering

- One graphics API per platform, and only that backend is compiled in: Windows DX 11.1, Linux OpenGL 4.4, Android GLES 3.1. Vulkan is no longer used.
- The interface is drawn only through the immediate-mode toolkit in `engine::ui`: a screen records a `ui::draw_list` once per frame with `ui::context`, and the GPU uploads that stream as one pass.
- Game screens in `game/src/ui` build their frame from the toolkit on every frame and keep only state between frames; they never own widgets or handles.
- Premultiply vertex colors and textures before upload so alpha is not applied twice.
- Use `dp` for all layout and sizes.
- Rebuild the depth/stencil buffer when the swap chain resizes, always taking the size from the back buffer itself rather than the recorded window size: a stencil buffer smaller than the render target makes the device drop every draw, so the whole UI disappears and reappears when the window shrinks.
- The toolkit lays out in dp; `ui::context` exposes the scale and the dp size of the frame: the scale carries a fixed boost, and the frame dp is the whole window with no safe-area or visual-margin inset, while `frame.viewport` is the same full rectangle for every layer.
- Touch and mouse both reach the layout through exactly one dp conversion; never divide an already-dp touch position by the scale again.
- One finger drives exactly one surface: a scrollbar thumb or slider knob grabs the finger on press, the pan yields to the holder, and only pointer release ends the drag. A vertical scrollbar answers a touch through a wide hit band, not its thin painted bar.
- The on-screen keyboard never resizes the game: the toolkit pans the whole frame up until the focused caret clears it, and shifts the pointer by the same pan, so no screen relayouts and controls stay under the finger.
- Hit-testing follows draw order: draw interactive widgets in the order they stack, and clear `frame.interactive` for content under a modal or popup, which is drawn from `frame.popups` afterwards. A scroll region clips its content: a control scrolled outside the visible box neither paints a hover state nor takes clicks.
- A transition that dims only part of the screen blocks input only over that part: a frame-wide guard over a partial mask strips the hover and press state off every control the mask never covered. Controls outside the mask keep animating and merely refuse to act until the transition settles.
- A list that reorders while dragging draws the held item last, so it floats above the remaining rows.
- Draw an image into a rectangle whose corners follow the surrounding card or bar radius, so no square corner shows over the filled shape.

# Audio

- Music always fades: `0.5` s in on start, out on stop, and a switch fades the old track out before the new one in. Never pass `0`.
- A track loops until an explicit stop or switch instruction arrives; only the host's server lets the global track end, so the global playlist can advance. Replay, the menu backdrop and the script editor preview always loop.
- Only the owner that started the audible track or voices may stop them, so a teardown never cuts what another owner just started.
- A voice never crosses floors: a ceiling blocks it completely, so the utterance is imperceptible everywhere — no audio, no dialog text, no history and no notice. A voice heard through a wall from a scene that echoes keeps its muffle and gains that scene's indoor echo.
- Online speech chunks reach playback untrimmed: a service streams exactly the speech it produced, so a trailing trim would cut real final consonants and devoiced endings with the closing chunk.
- Spoken voices are loudness-normalized on the host before broadcast, never resampled or trimmed: the first chunk of an utterance locks the gain every later chunk copies, and a preset's recorded file measures the whole file once, so clients, recordings, replays and exports all inherit one level under the `Voice volume` setting.

# Language

- Every glyph used in the UI must be a code point the device font actually covers; prefer common blocks for symbols such as arrows (`▲`/`▼`) and avoid obscure ones.
- The game supports Chinese and English. All visible text, including status, hints and error messages, goes through localization; never hardcode a single language.
- Localization IDs are `lowerCamelCase`; only IDs referenced by code or UI are allowed.
- Every language must define its own `language`-prefixed label key (`languageZh`, `languageEn`) for the language dropdown; the build enforces their presence.
- All visible text goes through `i18n::tr(i18n::key::id)`; code never holds visible text or a literal format string.
- Localization templates use `std::format` placeholder syntax, rendered by `i18n::format`.
- Button width comes from measured text width plus padding, border and corner radius, never a fixed width, which clips or offsets text. Three exception groups share a width that fills their column, growing past their share only if a label would clip: the four bottom-left buttons of the recording manager, the four bottom buttons of the join screen and the admin panel's column buttons; the first two reuse one shared action-group helper so the fold never drifts between them. Such a group folds onto more rows when its column can no longer hold it on one rather than clipping or spilling past the edge. A button is drawn alone in its own row and never inherits the height of a previous row. The play HUD's action buttons share one group width too: the larger of a fixed floor and the widest label.
- Buttons, inputs and dropdowns on the same row share one height, and the toolkit centers a button's text in its box; do not give one widget on a row a different height.

# Logging

- The engine provides one logging module. Every line starts with `[time ms] [INFO|WARN|ERROR] ` and goes to both console and log file with identical content. Multiline bodies are split into one prefixed record per line; bare lines are not allowed.
- Game logs and command-line errors both go through the logging module, never SDL's logger or raw stderr. SDL and third-party logs are taken over by the logging module, prefixed `[SDL:category]`, and reach both outputs; no warning may be silently lost.
- Only three levels: `ERROR` when result correctness is affected, `WARN` when degraded but still usable, `INFO` for diagnostics and timings.
- Log bodies are always localized and emitted in the game's current language. Log files go to `logs` under the user data directory, named by launch time, keeping only the most recent few.
- The inference module reports only a level, a stage code and numbers; the engine maps them to localized text. Never assemble sentences inside the dll.

# Windows console

- The Windows build ships one windowed executable: it never opens a console window, and its logs reach a terminal only when the game was started from one. Ctrl+C, Ctrl+Break and closing that terminal quit the game gracefully instead of killing it; see `docs/WINDOWS_CONSOLE.md`.
- Never call `AllocConsole`, and keep every terminal control handler in `apps`: the engine only logs.

# Theme

- Express hierarchy only through color steps and 1dp strokes; every screen and widget fills flat, and no gradient fill, box shadow, text shadow, filter or other decoration is available. The sole exception is text over uncontrolled footage: the menu backdrop subtitle, the replay clock and the play dialog's text lines paint a 1dp black offset copy at a share of the line's opacity.
- Every screen draws on the pure-black backdrop with no vignette, glow or other decoration on top; the main game has no page backdrop.
- Interpolate between two opaque colors on hover, press, focus and selection: every state change that changes color animates, never a hard switch. A control face may carry a constant `button_style::face_alpha` applied after that opaque blend, so the face reads translucent over footage while the stroke and label stay solid. Clickable controls keep the system default arrow cursor, never `pointer`.
- Mix each state share exactly once and land the pressed step last, so a control still sinks while selected; a second blend in the opposite direction, or the selected step landing after the press, erases the press.
- Disabled controls stop hover and press animation uniformly inside the widgets; do not add separate graying styles at the screen layer.
- The text input owns its caret and focus; use vertical padding so the content box equals the line height and the caret does not touch the border. Typing and pasting replace the selection before the length limit is checked, and a digits field filters only the incoming characters.
- One control has one implementation: bind the toolkit widget instead of drawing a copy. In particular the toolkit owns the only multi-line text editor (`text_area`), so a screen with wrapped text binds it and never implements its own caret, selection, scrolling or undo.
- `theme::rgb` is a plain function, so the theme's colour constants stay `const` instead of `inline constexpr`; they are the only exception to declaring a compile-time constant as `constexpr`.

## Cards

- Cards never have padding; the image reaches the card edge and keeps its ratio. They animate hover and press color, and the change must show over the image too, overlaying it.
- The bar and a card-filling image follow the card's corner radius; no square corners may show.
- The `plus card` (character and map cards) is always shown last.
- Map cards on the new-game screen fade in together once their thumbnails are in VRAM, and take no input until they settle.
- Character cards on the character-selection screen, map cards on the map-selection screen, and sprite cards in the expression list always show a red delete button (a cross) in the top-right; confirming also deletes the files on disk.

# Local inference

- At runtime always resolve the library and the model file relative to the executable's directory, never the working directory; the only public surface is the C ABI in `inference/include/manotete/inference/api.h`.
- Keep the model file's upstream name; no semantic renaming.
- Declare the device before the model and release it last; unloading the model reclaims only its own buffers.
- VRAM goes to the model first; reserve 256 MiB for the renderer when planning the translation model's GPU layer count.
- Auto-translation and loading the translation model are allowed only when `Speech synthesis` is checked: the stage exists to serve spoken utterances.

# Online speech synthesis

- Speech synthesis runs online only; its `Use online API` box is always checked and disabled.
- Translation keeps a switchable backend, but the stored choice is authoritative: an unusable chosen backend disables that stage with a `WARN` instead of rerouting it, an incomplete online configuration disables its stage the same way, and a stored local choice whose model is absent is rewritten to online once at startup so it never silently reverts later.
- Translation calls the provider's dedicated endpoint: DashScope's native Qwen-MT API or TokenHub's Hy-MT3 `/v1/api/translations`. TokenHub is mainland-only (`tokenhub-cn-guangzhou`); its keys are bound to one site, so never offer the Singapore site.
- Delivered speech is authoritative: once any audio arrives from an online service, the stage succeeds; only zero audio is an error.
- DashScope sends `input.language_hints` only for an utterance that was translated, using the translation target's TTS code, never the MT display name; an untranslated utterance sends no hint and lets the service detect the language itself. Fish has no language parameter and never receives a hint.
- A delivery tone reaches a model only where that model documents one: DashScope reads the natural-language `input.instruction`, Fish reads an inline bracket tag prefixed to the text after translation; the default tone sends nothing, and an unknown model is left untouched instead of receiving a prompt the service might reject.

# Screens

## General conventions

- The back button goes in the top-left, and every screen and region scrolls when content does not fit; a scrolling region yields its scrollbar band from the content only while the content actually overflows, and spends its full width otherwise. Every Back action also responds to Escape and Android Back; the topmost layer consumes it first, and returning from gameplay to the main menu requires confirmation.
- Dialog footers always put `Confirm`/`Delete` on the left and `Cancel` on the right; the title bar shows the localized title and the body does not repeat it. Esc closes a dialog and the title bar stays draggable, but clicking blank space outside neither closes nor hides it. Dialogs and popup panels clamp inside the window with a minimum margin on every edge; where the clamp bites, the body scrolls inside the panel and the footer stays pinned to the panel's bottom edge.
- A dialog keeps the title and text it opened with for its whole life including the fade out; a new error waits in a bounded queue while one is visible or fading, and a screen transition drops the confirmations and finished results of the screen just left while running jobs and the shared error dialog survive.
- While a modal or full-screen translucent panel is open, controls underneath neither respond to clicks nor keep hover highlights.
- File imports always run on a background thread without blocking the main thread.
- No input is accepted during a fade or while the screen is black.
- A screen that fades in over images keeps the transition black until those images are in VRAM, so nothing pops in after the fade.
- A click that starts a screen fade must still draw the outgoing screen on that frame; returning right after `set_screen` leaves the frame blank and flashes black.
- A teardown that drops textures waits until the transition covers the frame; destroying one the outgoing screen still draws makes that image vanish or flash white instead of fading out with the screen.
- A player dropped from a room returns to the main menu at once, with the reason in a dialog that fades in and out; the host returning to the menu closes the room for everyone, after telling each player why.
- Dragging to reorder starts on a press with a mouse and after a `500` ms long press on touch, where the held item snaps under the finger, the page does not scroll, and a long press released without moving activates nothing.

## Main menu

- The backdrop plays a random recording and never repeats one until the rotation runs out.
- The backdrop starts three seconds before a randomly chosen utterance, or at a random point when nobody spoke.

## About

- The list shows a row only for a component whose text this build embedded, so each binary lists what actually ships inside it; every shown dependency carries the license text of its own upstream file byte for byte, with the component name and its SPDX identifier above it; the stored text is never rewritten, and a symbol the interface font cannot draw is folded to ASCII only while drawing. The `Source Offer` row shows the written offer of `SOURCE_OFFER.md`, English only and without an SPDX identifier, its Markdown folded to prose (bullets keep one line each) only while drawing.
- Picking another row dissolves the document pane out and back in on the recording manager's cadence (`0.3` s out, `0.25` s in), swapping the document only at full transparency.

## Character editor

- Voice sample imports accept WAV/MP3/OGG and detect the format from the file content, so extension-less Android picks work; every source is decoded, loudness-normalized and re-encoded as OGG, and legacy MP3 files stay readable; a rejection names its reason (over 10 MiB, below 16 kHz, or outside `5~60 s`).
- Presets are edited in a modal inside the character editor: up to 16 per character, each a unique name, its speech text and an optional recorded voice imported with the same rules as the voice sample minus the duration window; a `Play`/`Stop` button auditions the selected preset's recorded voice. Confirm saves; Cancel restores the list and deletes voice files imported while it was open.
- The expression grid fades in after its images load.
- Names are unique per kind: trimmed and compared without ASCII case, a colliding rename is rejected instead of saving, the field snaps back to the stored name and a localized error dialog explains the rejection; a new character takes the next free numbered default name, and a package whose name another id already uses is rejected while the same id still asks to overwrite.

## Map editor

- Floor restoration must not sit inside the map-metadata cache guard, or re-entering an unchanged map skips it and no scene cards show.
- The map and scene editors share one texture set: opening or closing the scene editor must not release it, only leaving both screens does.
- `Map name` follows the character name rule: a rejected rename snaps the field back to the stored name and shows a localized error dialog instead of using the message line.
- The map's `Background` field is a multi-line text area that commits on focus loss and persists with the map; its text joins the persona in the computer players' system prompts.

## Script editor

- Every control hidden with the chrome, including disabled buttons, must fade out with it; gaps between chrome panels count as chrome so crossing them does not flicker.
- Dropdowns use the shared animated, scrollable engine panel; a press on an option must never reach the dialogue text area behind it.
- Stage sprites fade, cross-fade expressions and slide with the same constants as the played stage.
- A dialogue holds at most three speaking characters; the add button stays visible below the scrolling cards until the third.
- A lone speaking character is always centered and its position dropdown is disabled; two characters offer only left/right at the closer pair positions and may overlap, while three use left/center/right at the wider trio positions.
- The dialogue box has a fixed height; overflow scrolls inside it with the wheel or a one-finger drag.
- Scene fades hide sprites by full black, and the new cast fades in with the outgoing black.
- A preview holds black until its images are in VRAM (the current scene for Preview Scene, the whole script for Preview Script), then fades in the stage and dialog box while the text types in; a stage click completes the current line first and a further click advances.

## Loading screen

- Shader compilation, font baking and the old-version data migration share one startup loading screen that shows a single progress bar; do not bring back a splash per stage.
- During loading, the main thread only uploads textures within a per-frame budget so the frame rate does not collapse.
- Both stages persist their result under the preferences directory, keyed by everything that would change that result, so an update or a swapped font retires a stale cache instead of reading it.
- When both caches already answer the whole startup and nothing was migrated from the old data layout, the loading screen is skipped and the main menu fades in directly; any miss still shows it.

## Main game

- Standing, move, expression, preset and tone menus always end with a `Close menu` row.
- A character's presets show in a `Preset` button immediately left of the tone switch, hidden while the character has none: its menu sends one preset's speech, plays the preset's recorded voice directly (even with speech synthesis off, without synthesis or translation, and without an AI annotation), and a preset without a recorded voice goes through the ordinary synthesis path. Presets with their voice files travel inside character packages.
- The dialog box keeps a fixed height; overflowing text scrolls with the wheel or a one-finger drag.
- The dialog text types in with the newest character fading in, and a new utterance restarts the reveal from the first character.
- A status text change (such as `Translating` to `Synthesizing`) fades the old text out first and then fades the new text in; never swap directly.
- When processing utterances, the host must prevent two players speaking in the same scene at the same time from clearing each other.
- Top notices fade in, hold for 3 s and fade out; several stack downward from the top, at most five at once.
- Only speech audible from another scene raises a top notice, naming the character and keeping that utterance in gray in history; it never fills the dialog box or changes the current standing group. A presence notice names the character and, when it moves to another scene, that destination scene; a player joining or leaving the server names the nickname in every scene.
- An admin broadcast shows in the dialog box of every scene with no speaker name, enters the history as a speakerless line drawn in the small secondary style, ignores the running cooldown, and then starts the cooldown for every scene at once; a replay shows it the same way.
- The dialog's bottom-left marks AI-generated content: a computer player's text alone (`playAiTextNotice`), text and voice together (`playAiTextVoiceNotice`), or a person's voice alone (`playAiVoiceNotice`). History marks its lines the same way, as its own small 14 dp secondary line beneath the body (`playHistoryAiTextNotice`, `playHistoryAiTextVoiceNotice`, `playHistoryAiVoiceNotice`), and every utterance of a line whose speech was synthesized shows its own right-side Play/Stop button that plays that utterance alone; the stored and recorded line keeps the bare utterance, so the annotation never enters the context a computer player reads. A preset's recorded voice is not AI-generated, so it shows no annotation, and history utterances still carry their Play/Stop buttons.

### Utterance moderation

- Host-authoritative: runs only on the host, clients execute no moderation logic, and it is always on with no toggle.
- The host logs one `WARN` with the speaker's nickname and the blocked category.
- An admin broadcast passes the same moderation; a blocked one reports the rejection to the admin, sends nothing and starts no cooldown.

### Standing

- At most three characters stand together.
- A standing group has no leader: it hangs on one canonical member, choosing any member of it joins that whole group and moves only the chooser, and anyone leaving re-anchors the rest without disturbing them.
- Observers never stand, are hidden from the standing menu and are refused as its target. A computer player anchors its own group, never follows another, and counts against the three.

### Character sprites

- The sprite never goes half-transparent as a whole: an expression change blends the two pictures pixel by pixel in one command, so a pixel both images cover stays opaque and only the pixels that really differ fade.
- A sprite is sized by its width/height ratio only; a sprite whose expression is marked non-humanoid is fitted centred instead of filling the screen, and a character leaving the scene fades out instead of vanishing.
- Existing characters' movement is animated by a frame-rate-independent critically damped spring that is never interrupted.
- The side-by-side sprite group is fixed at the moment of the utterance and is not recomposed by later standing changes; only the next utterance replaces it.

### Computer players

- Host-only: the brains run in the host's server; admins on other machines add, watch and kick them through messages.
- A bot's voice sample and its presets' recordings resolve through the server's own resource catalog rather than the host client's mirror, and keep re-resolving until the files arrive.
- They are members of the one player list, hold slots against the room limit, and pass through the same moderation, cooldown and synthesis pipeline as a player; they hear exactly what a person at their position hears, and every line a bot reads — heard utterances, joins, leaves, moves and broadcasts — is fixed English named by bare character name, whatever the room's interface language is.
- A heartbeat calls every 10 s (a round whose only tool call is `do_nothing` pushes the next heartbeat to 30 s); an audible utterance triggers 1–3 s after its voice finished playing, only the lowest id in the speaker's scene answers it, and the speaker's own delivered utterance continues consecutive replies; a broadcast is heard by every bot, and one bot per scene answers once the cooldown it opened has passed.
- A bot whose call is running still keeps what it hears and sees — utterances, moves, joins and leaves — and the next call opens with one user message bundling everything since the previous one.
- A reply is cleaned before it can reach the room: inline thinking blocks are stripped from the body, and text that is empty or invalid UTF-8 after cleaning is never spoken, each with a `WARN`; nothing the model has not seen is dropped from its transcript either — an oversized unfolded tail is folded in and left to compression.
- A bot is offered a `speak_preset` tool when its character has presets and none otherwise: the call speaks that preset under the same rules as a human one, recorded voice playing directly without synthesis, translation or an AI annotation.
- A bot is also offered a `set_memo` tool: it keeps one short note to itself, overwriting or clearing it, and the note is re-injected into every later call so it survives context compression.
- A bot speaks before it moves: the move a reply asked for applies only once the utterance's voice has actually finished playing, immediately when nothing was published. A bot whose utterance nobody can perceive says nothing and is told so: with speech synthesis on, a listener within earshot in another scene counts, otherwise only its own scene does.
- The system prompt pins replies to spoken dialogue only — no expressions, inner thoughts or bracketed asides, one sentence per reply — and forbids answering its own utterances; the map's `Background` field joins the persona in it, and the full prompt structure lives in `docs/BOT_PROMPTS.md`.
- A delivery tone is sticky: a tool switches the tone of every later utterance until the bot changes it again or clears it, and the tool is offered only when the room's speech model supports one.
- Chat always uses the online provider without streaming and always asks for thinking under one fixed 32K budget, which only `qwen4-max` leaves to the provider default; once a call reports over 100K prompt tokens the same model compresses the context before the next call is sent, a failed compression is retried, two failures in a row discard the conversation, and the conversation window loads history 20 lines per page.
- An utterance the scene's cooldown refuses is not broadcast, not reported to the bot or anyone, and is removed from the bot's context; the same round's other tool calls still apply. An utterance the room's moderation blocks is removed from its context the same way, but the bot is told the line was refused and never spoken, so it can say something else; no cooldown starts.
