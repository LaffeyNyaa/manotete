# Credits

Manotete is built with, and ships, the following third-party work. The full legal
statements, version numbers, copyright lines and license texts are in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and [licenses/](licenses/).

Manotete itself is Copyright (C) 2026 LaffeyNyaa and is licensed under the GNU
Affero General Public License, version 3 or (at your option) any later version;
see [NOTICE.txt](NOTICE.txt) and [LICENSE.txt](LICENSE.txt). The source offer
that the AGPL requires ships as [SOURCE_OFFER.md](SOURCE_OFFER.md).

Desktop builds link the runtime libraries statically into the shipped binaries;
Android builds link them dynamically. The build tooling runs only on the
developer machine and is not redistributed.

Every component's license text is stored byte for byte in its own file under
[`licenses/`](licenses/), named after the component (`sdl.txt`, `freetype.txt`, …); the
`About the Game` page inside the game shows the stored text of every component that ships
inside each build, together with the written offer of [SOURCE_OFFER.md](SOURCE_OFFER.md).

## Runtime libraries (shipped)

| Library       | Upstream                                        | License                    | Used for                                             |
| ------------- | ----------------------------------------------- | -------------------------- | ---------------------------------------------------- |
| SDL           | https://www.libsdl.org                          | zlib, BSD-3-Clause, SunPro | windowing, input, audio output                       |
| FreeType      | https://www.freetype.org                        | FTL or GPL-2.0-or-later    | font loading and glyph rasterization                 |
| zlib          | https://www.zlib.net                            | zlib                       | ZIP containers and compression streams               |
| miniz         | https://github.com/richgel999/miniz             | MIT                        | in-memory deflate compression and decompression      |
| libWebP       | https://github.com/webmproject/libwebp          | BSD-3-Clause               | character sprite and scene image codec               |
| libyuv        | https://chromium.googlesource.com/libyuv/libyuv | BSD-3-Clause               | YUV conversion and plane scaling                     |
| dr_mp3        | https://github.com/mackron/dr_libs              | Unlicense                  | MP3 decoding for legacy voices, recordings and music |
| libvorbis     | https://github.com/xiph/vorbis                  | BSD-3-Clause               | OGG music decoding and encoding                      |
| libogg        | https://www.xiph.org/ogg                        | BSD-3-Clause               | Ogg container layer (via libvorbis)                  |
| SpeexDSP      | https://speex.org                               | BSD-3-Clause               | voice sample-rate conversion                         |
| ENet          | https://github.com/lsalzman/enet                | MIT                        | multiplayer UDP networking                           |
| libcurl       | https://curl.se                                 | curl, ISC                  | HTTPS transport for the online speech APIs           |
| Mbed TLS      | https://github.com/Mbed-TLS/mbedtls             | Apache-2.0                 | TLS for libcurl on Android                           |
| OpenSSL       | https://www.openssl.org                         | Apache-2.0                 | TLS for libcurl on Linux                             |
| nlohmann-json | https://github.com/nlohmann/json                | MIT                        | settings, character/map data, localization           |
| stb           | https://github.com/nothings/stb                 | MIT or Unlicense           | small image and utility helpers                      |
| PicoSHA2      | https://github.com/okdshin/PicoSHA2             | MIT                        | SHA-256 digests for challenges and file caches       |
| spdlog        | https://github.com/gabime/spdlog                | MIT                        | console and log-file logging                         |
| cpp-base64    | https://github.com/ReneNyffenegger/cpp-base64/  | custom permissive          | base64 for online API payloads                       |
| utf8cpp       | https://github.com/nemtrif/utfcpp               | BSL-1.0                    | UTF-8 decoding and validation                        |
| scope-guard   | https://github.com/ricab/scope_guard            | Unlicense                  | scope-exit cleanup guards                            |

The main menu's repository link uses the official `mark-github-16` Octicon from
<https://github.com/primer/octicons> (MIT), rasterized to WebP without changing its path.

## Build-time / host tooling (not shipped)

| Tool                             | Upstream                                      | License                                         | Used for                             |
| -------------------------------- | --------------------------------------------- | ----------------------------------------------- | ------------------------------------ |
| glslang                          | https://github.com/KhronosGroup/glslang       | BSD-3-Clause / MIT / Apache-2.0 (+ see notices) | GLSL 440 masters to SPIR-V           |
| SPIRV-Cross                      | https://github.com/KhronosGroup/SPIRV-Cross   | Apache-2.0 (+ Khronos free-use)                 | SPIR-V to HLSL / GLSL / GLSL ES      |
| SPIRV-Headers                    | https://github.com/KhronosGroup/SPIRV-Headers | MIT (+ CC-BY-4.0 docs)                          | SPIR-V definitions (via SPIRV-Cross) |
| vcpkg and its helper ports       | https://github.com/microsoft/vcpkg            | MIT                                             | dependency acquisition and build     |
| Gradle wrapper (`apps/android/`) | https://gradle.org                            | Apache-2.0                                      | Android packaging                    |
| `fxc` (Windows SDK)              | https://learn.microsoft.com                   | Microsoft SDK terms                             | HLSL to DXBC at build time           |

## Test-only (not shipped)

| Library | Upstream                           | License | Used for                  |
| ------- | ---------------------------------- | ------- | ------------------------- |
| Catch2  | https://github.com/catchorg/Catch2 | BSL-1.0 | unit tests for pure logic |

## AI model (downloaded during the build)

See <https://huggingface.co/LaffeyNyaa/manotete> for the modification notice; model details are in
the upstream model card linked below, and the model's license text ships in `licenses/` and is
embedded and shown on the About screen only by builds that carry inference.

| Model       | Upstream                                        | License    | Text                  | Used for                                |
| ----------- | ----------------------------------------------- | ---------- | --------------------- | --------------------------------------- |
| Hy-MT2-1.8B | https://huggingface.co/tencent/Hy-MT2-1.8B-GGUF | Apache-2.0 | `licenses/hy-mt2.txt` | text translation for synthesized speech |

## Vendored upstream source

`third_party/sdl3/android/java/org/libsdl/app/` holds SDL's Android Java support layer
(12 files), vendored unmodified. See `third_party/sdl3/README.md`.
`third_party/dr_mp3/dr_mp3.h` holds the dr_mp3 v0.7.4 single-file MP3 decoder, vendored
unmodified from upstream commit `aec2dd2`; its license text is stored in `licenses/dr_mp3.txt`
and, being a public-domain grant, needs no notice inside the binary.

## Not third-party work

The game ships no fonts. UI fonts are loaded from the player's own device at runtime. Apart from
the Octicon-derived repository icon credited above, all bundled art and audio belongs to this
project or was imported by the player.
