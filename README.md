# Manotete

English | [中文](README_ZH.md)

Manotete is a multiplayer online visual novel game written in C++20. Everything is authored inside the game: players create characters with voice samples, draw maps and scenes, write the dialogues in a script editor, and then gather in a networked room where speech is heard in 3D and every session is recorded for replay.

## Features

- Characters, maps and scripts authored in-game; rooms hosted or joined over ENet. Both the protocol version and the game version must match the room to join: a server whose versions differ is marked incompatible in the server list, and a refused join shows the reason on the join screen.
- Room script playback: any logged-in admin can add a script from their own library; the room carries a self-contained snapshot of its scenes, sprites, music and voices, and everyone watches the same staged story with the room's controls hidden until it ends.
- Voice played in 3D space: attenuation with distance, floors that block speech completely, muffled walls and indoor echo.
- Speech synthesis through the online APIs only: DashScope and Fish Audio, with manually entered, externally created Fish Audio voice IDs, and a selectable delivery tone (happy, sad, angry, gentle, excited, fearful). Translation runs either through the online APIs (DashScope and TokenHub) or through the local Hy-MT2 model hosted by the optional inference module. The local inference module is not finished yet, so the local translation path is work in progress; see [Status](#status).
- Character presets: saved lines with optional recorded voices, sent from the dialog's preset button; a recorded preset voice plays as recorded, without synthesis or translation.
- Admin-created items: each carries an optional image, a name, a description and a location on a scene, a unique role or a player; players show, give, drop and search them from the backpack, and computer players use the same actions.
- Computer players: host-driven characters that join the room, hear what a person at their position hears, act through tools (move, expression, delivery tone) and talk through the online chat APIs of DashScope, TokenHub and DeepSeek.
- Every session recorded automatically and replayable from any observer position; recordings can also run as the menu backdrop.
- Windows (DirectX 11.1), Linux (OpenGL 4.4) and Android (GLES 3.1), plus a headless mode for dedicated hosting.

## Building

You need Python 3, CMake, a C++20 toolchain (MSVC, Clang or GCC; the code uses C++20 designated initializers, so GCC must be 15 or newer) and vcpkg with `VCPKG_ROOT` configured. Then run:

```
python scripts/build.py [--msvc|--clang|--gcc|--android] [--debug|--release|--minsizerel] [--inference] [--no-tests]
```

The game lands in `build/<toolchain>-<configuration>/dist`. `--inference` additionally builds the local inference library and downloads its translation GGUF model from HuggingFace. Android builds also need the Android SDK/NDK and a JDK, and are signed with the key named by `ANDROID_KEYSTORE_PATH` and `ANDROID_KEYSTORE_PASSWORD`.

Downloads made while building use each tool's own proxy configuration: vcpkg and curl follow the standard `HTTP_PROXY`/`HTTPS_PROXY` environment variables (vcpkg also picks up the Windows system proxy), and Gradle reads its proxy from the `systemProp.*` properties in `~/.gradle/gradle.properties`. The build scripts never set a proxy themselves.

## Status

The local inference module is unfinished and hosts only the Hy-MT2 translation model; speech synthesis always runs through the online APIs. Its model loading, GPU pipelines and their numeric paths may still change without notice, and a `--inference` build is a work-in-progress artefact rather than a supported feature. The online speech and translation APIs are unaffected and remain fully usable.

## Documentation

- [`docs/`](docs/) — game concept, screens, lobby, items, recording, command line and release process.
- [`AGENTS.md`](AGENTS.md) — coding, build and rendering conventions.

## License

Manotete is licensed under the GNU Affero General Public License, version 3 or later (AGPL-3.0-or-later); see [`LICENSE.txt`](LICENSE.txt). Third-party components and their exact license texts are listed in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) and [`licenses/`](licenses/), with brief acknowledgements in [`CREDITS.md`](CREDITS.md); the written offer for AGPL sources is in [`SOURCE_OFFER.md`](SOURCE_OFFER.md).
