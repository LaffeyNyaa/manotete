# Third-Party Notices

Manotete (the "Game") is C++20 multiplayer visual-novel software that incorporates the
third-party work listed below. This document states, for each component: the resolved version,
the SPDX license identifier (or the license's own name where no SPDX id applies), the upstream
project, the copyright or notice line exactly as it appears in the upstream license file, and
the file under [licenses/](licenses/) that holds that component's license text.

See [CREDITS.md](CREDITS.md) for the short acknowledgement page.

## How the license texts in `licenses/` were obtained

`licenses/` holds one file per component, named after the component (`licenses/sdl.txt`,
`licenses/freetype.txt`, `licenses/libcurl.txt`, …), and the Game's own license stays at
[LICENSE.txt](LICENSE.txt). Each file is the upstream license file of the exact version this
build resolves, stored byte for byte: nothing is paraphrased, truncated, re-wrapped or
deduplicated, so any stored file can be compared with its upstream copy by hash or by `diff`
without normalising anything first. Components that ship the same kind of license therefore keep
separate copies, each carrying its own copyright lines: zlib and libWebP both use permissive texts
and store 1002 and 2932 bytes respectively, and the MIT and BSD-3-Clause texts likewise appear
once per component rather than once per identifier.

Every text that arrives through a vcpkg port was downloaded from the upstream project at the tag
vcpkg resolved for the pinned baseline and then compared with the copy vcpkg already had in its
build tree (`buildtrees/<port>/src/<resolved directory>`) by `SHA256`; all of them matched.
Components that do not come from a vcpkg port record their own upstream source — a tag, a
revision, or the commit a vendored file was taken from — in their sections below. The bytes and
hash quoted per component below are of the stored file, so the check can be repeated with
`Get-FileHash licenses/<component>.txt -Algorithm SHA256`.

Several components publish more than one text, and they are stored as one file per component,
joined with a single blank line between parts, each part verbatim:

- `licenses/freetype.txt`: `LICENSE.TXT`, then `docs/FTL.TXT`, then `docs/GPLv2.TXT` of
  FreeType 2.15.0 (2149 + 6743 + 17994 bytes; `LICENSE.TXT` is the file that offers the
  choice between the two licenses).
- `licenses/spirv-cross.txt`: `LICENSE` (Apache-2.0), then `LICENSES/CC-BY-4.0.txt`, then
  `LICENSES/LicenseRef-KhronosFreeUse.txt`, then `LICENSES/MIT.txt` of SPIRV-Cross 1.4.363.0
  (11358 + 16814 + 1305 + 1108 bytes).
- `licenses/spirv-headers.txt`: the aggregate `LICENSE` of SPIRV-Headers 1.4.363.0, which
  already embeds the `Files:` blocks for the MIT, CC-BY-4.0 and Khronos free-use grants.
- `licenses/sdl.txt`: SDL's `LICENSE.txt` (zlib), then `src/video/yuv2rgb/LICENSE` (BSD-3-Clause),
  then the quoted `fdlibm` notice of `src/libm` — the licenses of code the static library
  compiles in.
- `licenses/libwebp.txt`: `COPYING`, then `PATENTS` of libWebP 1.6.0.
- `licenses/libcurl.txt`: `COPYING`, then the quoted ISC notice of `lib/curlx/inet_ntop.c` and
  `inet_pton.c` of curl 8.23.0.

Two display notes, neither of which changes a stored byte:

- A handful of upstream texts use typographic symbols (the copyright sign, en and em dashes,
  curly quotes). The device font the interface uses covers the Latin alphabet but not those
  symbols, and the text rasterizer prints a question mark for a glyph a face lacks. The About
  page therefore folds those symbols to ASCII while drawing them; the files themselves and
  every other consumer of `licenses/` keep the upstream characters.
- The About page also re-flows each text into paragraphs for display. The stored files keep
  the upstream line breaks. The embedder folds CRLF endings to LF when it prepares a text for
  the binary, so `licenses/miniz.txt` — the one stored file upstream publishes with CRLF — reaches
  the About page with LF endings. The stored bytes keep their CRLF.

## Distribution summary

- Linked into the shipped binaries: on Windows the libraries are static (triplet
  `x64-windows-static-md`), on Linux they are static too (`x64-linux-static`), and on Android
  they are dynamic, from a custom triplet. The set is SDL 3,
  FreeType, zlib, miniz, libWebP, libyuv, dr_mp3 (vendored header), libvorbis, libogg, SpeexDSP,
  ENet, libcurl, nlohmann-json, stb, PicoSHA2, cpp-base64, utf8cpp, spdlog, scope-guard
  (header-only),
  plus the platform's TLS library — Mbed TLS on Android, OpenSSL outside Windows and Android.
- Every one of them has its own text in `licenses/`, and each binary compiles the texts of the components that actually ship inside it on its
  platform — never a build-time tool's, the test framework's, a TLS library another platform links, or a component whose license needs no
  notice in a binary distribution (dr_mp3, scope-guard) — stored deflate-compressed and shown
  byte for byte; no package — desktop or Android — carries separate license files, and each release publishes the complete source of the same
  tag alongside the packages.
- The complete corresponding source of the game is offered in
  [SOURCE_OFFER.md](SOURCE_OFFER.md), which lives in the repository and in the
  published source of every release.
- Shipped as an image asset: the GitHub Octicon used by the main menu's repository link,
  rasterized losslessly from the upstream SVG and tinted at draw time.
- Built into the shipped inference dynamic library only, on Windows/Linux: the shader sources
  generated from the GLSL 440 masters. No host tool code is linked into the shipped programs.
- Not shipped at all (host build tooling, triplet `x64-windows`): glslang, SPIRV-Cross,
  SPIRV-Headers (transitive via SPIRV-Cross), vcpkg and its helper ports, the Gradle wrapper,
  and the Windows SDK `fxc`. None of them reaches a player's binary, so none of them has a row
  on the About screen; their texts stay in `licenses/` so a build can be traced.
- Built only for the Linux target and never shipped: the `sdl3[dbus]` chain behind its default
  `ibus` feature (`dbus`, `expat`, `libsystemd`, `libcap`, `liblzma`, `libmount`, `libxcrypt`,
  `lz4`, `zstd`). SDL loads the system's D-Bus at runtime, so none of it is linked into or
  distributed with the game; no text is stored for them.
- Not shipped (test-only, same target triplet): Catch2, likewise without an About row.
- Distributed as the headless server image `ghcr.io/laffeynyaa/manotete`, built in `docker/`
  from `ubuntu:24.04`; the runtime layer installs Ubuntu's `ca-certificates`, `jq` and `unzip`.
  The image carries the same game binary as the desktop archives, whose About screen holds the texts of the components that
  binary ships with, and each Ubuntu package's own license text travels inside the image under `/usr/share/doc`.
- The About screen lists exactly the components whose texts ship inside the binary: everything
  above under "linked into the shipped binaries" except the public-domain decoder and scope-guard, the Octicon
  image asset and, in builds that include inference, the translation model; its `Source Offer` row
  additionally carries the written offer of `SOURCE_OFFER.md` instead of a component's text.
- Downloaded on demand by `--inference` from <https://huggingface.co/LaffeyNyaa/manotete>, which
  publishes the model license and attribution; not shipped in the source tree or the default build.

---

# 1. Runtime libraries (shipped)

## SDL 3.4.20 — direct dependency

- Upstream: <https://www.libsdl.org> / <https://github.com/libsdl-org/SDL>
- SPDX: `Zlib AND BSD-3-Clause AND SunPro` (the overlay port records `Zlib AND MIT AND Apache-2.0 AND BSD-3-Clause`)
- License file: [licenses/sdl.txt](licenses/sdl.txt) — 2745 bytes, SHA-256
  `29EDFC42157090C234EFF27166670848BC9578106D1F27AB33980F08AD3135D9`, three upstream files
  joined in the order SDL's own tree presents them, each byte for byte:
  1. <https://raw.githubusercontent.com/libsdl-org/SDL/release-3.4.20/LICENSE.txt> (tag
     `release-3.4.20`) — the zlib text; identical to the resolved tree in vcpkg's build tree.
  2. <https://raw.githubusercontent.com/libsdl-org/SDL/release-3.4.20/src/video/yuv2rgb/LICENSE> —
     the BSD-3-Clause text of the YUV conversion code from Adrien Descamps.
  3. The notice of the Sun Microsystems `fdlibm` code in `src/libm` (`e_atan2.c` and its siblings),
     quoted verbatim, because that code carries no standalone license file.
- Copyright lines, as they appear in those files:

  > `Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>`
  > `Copyright (c) 2016, Adrien Descamps`
  > `Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.`

- Why three texts and not only the zlib one: SDL's `LICENSE.txt` contains only the zlib text;
  the other two licenses belong to code the static library compiles in and the binary links, and
  BSD-3-Clause requires its notice to travel with binary distributions. The linked objects are
  present in the debug symbol database of the shipped executable (`yuv_rgb_std`, `SDL_yuv`).
- Used for: window creation, input, audio output, and the Android platform layer.
- The vendored Android Java layer from this same release is covered in section 4.

## FreeType 2.15.0 — direct dependency

- Upstream: <https://www.freetype.org>
- SPDX: `FTL OR GPL-2.0-or-later` — the project uses it under the FTL. The component's own
  `LICENSE.TXT` states the choice and names both files, so all three are stored:
  [licenses/freetype.txt](licenses/freetype.txt) — 26888 bytes, SHA-256
  `e27be93476f83ea10c53f2c5c14505ebd2c591206914079bc23d2bfe4a12c991`, from
  <https://raw.githubusercontent.com/freetype/freetype/VER-2-15-0/LICENSE.TXT>,
  <https://raw.githubusercontent.com/freetype/freetype/VER-2-15-0/docs/FTL.TXT> and
  <https://raw.githubusercontent.com/freetype/freetype/VER-2-15-0/docs/GPLv2.TXT> (tag
  `VER-2-15-0`), joined in that order as described above.
- Copyright lines, as they appear in `docs/FTL.TXT`:

  > `Copyright 1996-2002, 2006 by`
  > `David Turner, Robert Wilhelm, and Werner Lemberg`

- FTL attribution note: paragraph (b) of the FTL asks that products using the FreeType Project
  cite it in their documentation; this document and `CREDITS.md` serve that purpose.
- Used for: font face loading and glyph rasterization for the UI. Fonts themselves are loaded
  from the player's device and are not part of FreeType's distribution.

## zlib 1.3.2 — direct dependency (also via FreeType, curl, libWebP)

- Upstream: <https://www.zlib.net>
- SPDX: `Zlib`
- License file: [licenses/zlib.txt](licenses/zlib.txt) — 1002 bytes, SHA-256
  `e32ff4e00d9d94930537635291da39e7e612703334bf6fde8c7f1686fe8a45a2`, from
  <https://raw.githubusercontent.com/madler/zlib/v1.3.2/LICENSE> (tag `v1.3.2`); identical to
  the resolved tree in vcpkg's build tree.
- Copyright line, as it appears in `LICENSE` (under the heading `Copyright notice:`):

  > `(C) 1995-2026 Jean-loup Gailly and Mark Adler`

## miniz 3.1.2 — direct dependency

- Upstream: <https://github.com/richgel999/miniz>
- SPDX: `MIT`
- License file: [licenses/miniz.txt](licenses/miniz.txt) — 1184 bytes, SHA-256
  `0115478D567121238CF6CC1C0C361926CF07A49D9E4C9E66DA97FAC6A01646B3`, from
  <https://raw.githubusercontent.com/richgel999/miniz/3.1.2/LICENSE> (tag `3.1.2`); identical to
  the resolved tree in vcpkg's build tree. The file keeps the CRLF line endings upstream stores
  it with, rather than being normalised.
- Copyright lines, as they appear in `LICENSE`:

  > `Copyright 2013-2014 RAD Game Tools and Valve Software`
  > `Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC`

- Used for: in-memory deflate compression and decompression (`tinfl`/`tdefl`), alongside zlib,
  which keeps serving the ZIP container and the general-purpose streams.

## libWebP 1.6.0 — direct dependency

- Upstream: <https://github.com/webmproject/libwebp>
- SPDX: `BSD-3-Clause` (the `PATENTS` file adds a patent grant, not another license identifier)
- License file: [licenses/libwebp.txt](licenses/libwebp.txt) — 2932 bytes, SHA-256
  `6DE6FE48FF7B249A51EC5522D1AF618DD50EFFC6F030FD24E17878566AD2CA5D`, the two upstream files
  joined in the order vcpkg's port publishes them, each byte for byte:
  <https://raw.githubusercontent.com/webmproject/libwebp/v1.6.0/COPYING> (tag `v1.6.0`) and
  <https://raw.githubusercontent.com/webmproject/libwebp/v1.6.0/PATENTS>.
- Copyright line, as it appears in `COPYING`:

  > `Copyright (c) 2010, Google Inc. All rights reserved.`

- The `PATENTS` text is the additional IP rights grant Google attaches to the WebM codecs; it
  ships next to the license because the port's resolved copyright file carries both.
- Used for: character sprite, map thumbnail and scene image decoding and encoding in the editors.

## libyuv 1916 — direct dependency

- Upstream: <https://chromium.googlesource.com/libyuv/libyuv>
- SPDX: `BSD-3-Clause` — the Google-flavoured three-clause text, whose third clause names Google
  rather than the project. vcpkg's port metadata declares no license at all.
- License file: [licenses/libyuv.txt](licenses/libyuv.txt) — 1506 bytes, SHA-256
  `2B2CC1180C7E6988328AD2033B04B80117419DB9C4C584918BBB3CFEC7E9364F`, the `LICENSE` of the
  revision vcpkg resolves (`d98915a654d3564e4802a0004add46221c4e4348`, the tree whose
  `include/libyuv/version.h` reads `LIBYUV_VERSION 1916`), fetched from
  <https://chromium.googlesource.com/libyuv/libyuv/+/d98915a654d3564e4802a0004add46221c4e4348/LICENSE>;
  identical to the resolved tree in vcpkg's build tree.
- Copyright line, as it appears in `LICENSE`:

  > `Copyright 2011 The LibYuv Project Authors. All rights reserved.`

- Used for: YUV colour conversion and plane scaling of captured frames, which no longer go
  through a hand-written conversion path.
- Transitive JPEG codec, deliberately not carried as a row: vcpkg's port links `JPEG::JPEG` when
  the triplet provides libjpeg-turbo (3.2.1), and libyuv then compiles its MJPEG decoder against
  it. That decoder is a separate object file in libyuv's static archive and reaches the binary
  only if the game calls libyuv's MJPEG entry points, which it does not, so no libjpeg-turbo
  object is in any shipped binary and no text is stored for it. A build that ever calls those
  entry points must add `licenses/libjpeg-turbo.txt` (libjpeg-turbo's `LICENSE.md`, SPDX
  `IJG AND BSD-3-Clause AND Zlib`) and its About row first.

## dr_mp3 v0.7.4 (vendored) — direct dependency

- Upstream: <https://github.com/mackron/dr_libs>
- Vendored verbatim as [third_party/dr_mp3/dr_mp3.h](third_party/dr_mp3/dr_mp3.h) — 198998 bytes,
  SHA-256 `f5c8020eeebb79877184432efdd2651f24869f5bb8f379d45450fd0aed1ee915` — from upstream commit
  [`aec2dd20667f54acfdb66031217df6d240f56c52`](https://github.com/mackron/dr_libs/commit/aec2dd20667f54acfdb66031217df6d240f56c52),
  the release commit of dr_mp3 v0.7.4 (2026-10-31). It is a header-only library: the implementation
  is compiled exactly once, from `engine/src/media/audio_mp3.cpp`, which is the only file that
  defines `DR_MP3_IMPLEMENTATION`.
- SPDX: `Unlicense` — upstream offers the choice of public domain or MIT-0; this project uses
  dr_mp3 under the public-domain grant.
- License file: [licenses/dr_mp3.txt](licenses/dr_mp3.txt) — 2598 bytes, SHA-256
  `dd1c647e6f767f8ff4b2dfae0fed314726600a01e0cf1ef556afddd5fa96ff15`, the upstream `LICENSE` of the
  same commit byte for byte; it carries both alternative grants.
- The text is not compiled into the binaries and the About screen shows no row for it: the
  public-domain grant places no notice condition on a binary distribution, and the About screen is
  scoped to texts a build must carry. The file stays in `licenses/` so a build can be traced.
- Notice lines, as they appear at the top of `dr_mp3.h` and in the stored license:

  > `MP3 audio decoder. Choice of public domain or MIT-0. See license statements at the end of this file.`
  > `This is free and unencumbered software released into the public domain.`

- dr_mp3's decoder derives from minimp3 (the header says so and quotes its CC0 dedication at the
  bottom); the project no longer uses the `minimp3` vcpkg port, so that port's separate text is
  gone with it.
- Used for: decoding MP3 files, including imported voice samples and recorded voices.
- MP3 decoding only reads legacy files and imports; the project no longer encodes MP3.

## GitHub Octicon `mark-github-16` — image asset

- Upstream: <https://github.com/primer/octicons> (the `mark-github-16.svg` icon)
- SPDX: `MIT`
- License file: [licenses/octicons.txt](licenses/octicons.txt) — 1068 bytes, SHA-256
  `da259c8bd0de62713ccdcf88910aebca810644f98c2c912bad814fc79ea778df`, from
  <https://raw.githubusercontent.com/primer/octicons/main/LICENSE> (branch `main`, the state the
  icon was taken from, since the icon is not a vcpkg dependency).
- Copyright line, as it appears in Octicons' `LICENSE`:

  > `Copyright (c) 2026 GitHub Inc.`

- The SVG was fetched from
  <https://raw.githubusercontent.com/primer/octicons/main/icons/mark-github-16.svg> and
  rasterized to [`assets/icons/github.webp`](assets/icons/github.webp). Only the fill color was
  set to white so the UI can tint it; the path data was not changed.
- Used for: the repository link button in the main menu, indicating that the button opens this
  project's repository.

## libvorbis 1.3.7 — direct dependency

- Upstream: <https://github.com/xiph/vorbis>
- SPDX: `BSD-3-Clause`
- License file: [licenses/libvorbis.txt](licenses/libvorbis.txt) — 1470 bytes, SHA-256
  `ec1815db59fcd302846df949d7424876cb2e2dc5ed1606c5fb0b36787b1cf43a`, from
  <https://raw.githubusercontent.com/xiph/vorbis/v1.3.7/COPYING> (tag `v1.3.7`); identical to
  the resolved tree in vcpkg's build tree.
- Copyright line, as it appears in `COPYING`:

  > `Copyright (c) 2002-2020 Xiph.org Foundation`

- Used for: decoding OGG music at runtime and encoding imported voices and music (from MP3, OGG
  and other sources) to OGG at Vorbis VBR quality 4.

## libogg 1.3.6 — transitive (via libvorbis)

- Upstream: <https://www.xiph.org/ogg>
- SPDX: `BSD-3-Clause`
- License file: [licenses/libogg.txt](licenses/libogg.txt) — 1466 bytes, SHA-256
  `d2ab5758336489da61c12cc5bb757da5339c4ae9001f9bb0562b4370249af814`, from
  <https://raw.githubusercontent.com/xiph/ogg/v1.3.6/COPYING> (tag `v1.3.6`); identical to the
  resolved tree in vcpkg's build tree.
- Copyright line, as it appears in `COPYING`:

  > `Copyright (c) 2002, Xiph.org Foundation`

- Used for: the Ogg container layer that carries the Vorbis audio packets.

## SpeexDSP 1.2.1 — direct dependency

- Upstream: <https://speex.org> / <https://github.com/xiph/speexdsp>
- SPDX: `BSD-3-Clause`
- License file: [licenses/speexdsp.txt](licenses/speexdsp.txt) — 1773 bytes, SHA-256
  `2654A4264B2BFE298DEDC508748D140111840C315CC8EB646A3A68C13FA75B01`, the `COPYING` of
  SpeexDSP 1.2.1 from
  <https://raw.githubusercontent.com/xiph/speexdsp/SpeexDSP-1.2.1/COPYING> (tag `SpeexDSP-1.2.1`);
  identical to the resolved tarball in vcpkg's build tree, whose only patch touches the jitter
  buffer.
- Copyright lines, as they appear in `COPYING`:

  > `Copyright 2002-2008 Xiph.org Foundation`
  > `Copyright 2002-2008 Jean-Marc Valin`
  > `Copyright 2005-2007 Analog Devices Inc.`
  > `Copyright 2005-2008 Commonwealth Scientific and Industrial Research Organisation (CSIRO)`
  > `Copyright 1993, 2002, 2006 David Rowe`
  > `Copyright 2003 EpicGames`
  > `Copyright 1992-1994 Jutta Degener, Carsten Bormann`

- Used for: sample-rate conversion of played and exported voice audio, so a decoded utterance
  reaches the mixer at the device rate without a hand-written resampler.

## ENet 1.3.18 — direct dependency

- Upstream: <https://github.com/lsalzman/enet>
- SPDX: `MIT`
- License file: [licenses/enet.txt](licenses/enet.txt) — 1060 bytes, SHA-256
  `a29cd246638974da7c6edf423a0a69d4a6f7d759940b7cfa9a2bc3442ac3834c`, from
  <https://raw.githubusercontent.com/lsalzman/enet/v1.3.18/LICENSE> (tag `v1.3.18`); identical
  to the resolved tree in vcpkg's build tree.
- Copyright line, as it appears in `LICENSE`:

  > `Copyright (c) 2002-2024 Lee Salzman`

- Used for: reliable UDP transport for the multiplayer session.

## curl 8.23.0 (libcurl) — direct dependency

- Upstream: <https://curl.se>
- SPDX: `curl AND ISC` (vcpkg port metadata records `curl AND ISC AND BSD-3-Clause`)
- License file: [licenses/libcurl.txt](licenses/libcurl.txt) — 1957 bytes, SHA-256
  `6BC338EF75ACD926943A509152574EA23F1E1F6154983D647427A739B54F9A38`, two notices joined in the
  order the resolved port publishes them, each byte for byte:
  1. <https://raw.githubusercontent.com/curl/curl/curl-8_23_0/COPYING> (tag `curl-8_23_0`) — the
     curl license; identical to the resolved tree in vcpkg's build tree.
  2. The ISC notice of `lib/curlx/inet_ntop.c` and `inet_pton.c`, quoted verbatim from the source
     file, because curl ships that helper code without a standalone license file.
- Copyright lines, as they appear in `COPYING` and in the ISC notice:

  > `Copyright (c) 1996 - 2026, Daniel Stenberg, <daniel@haxx.se>, and many`
  > `contributors, see the THANKS file.`
  > `Copyright (C) 1996-2022  Internet Software Consortium.`

- The `BSD-3-Clause` identifier in the port metadata comes from further helper code bundled in
  curl's tree (`lib/vquic`, `lib/md4`, `lib/md5`); none of it is linked into the shipped binaries.
- Used for: HTTPS transport for the online speech synthesis, translation and voice
  enrollment services.

## nlohmann-json 3.12.0 — direct dependency

- Upstream: <https://github.com/nlohmann/json>
- SPDX: `MIT`
- License file: [licenses/nlohmann-json.txt](licenses/nlohmann-json.txt) — 1076 bytes, SHA-256
  `46a65cffd1ea955132d95a8dd921640714a8d6b537d2e4e482d31145ae95b603`, from
  <https://raw.githubusercontent.com/nlohmann/json/v3.12.0/LICENSE.MIT> (tag `v3.12.0`);
  identical to the resolved tree in vcpkg's build tree.
- Copyright line, as it appears in `LICENSE.MIT`:

  > `Copyright (c) 2013-2025 Niels Lohmann`

- Used for: settings, character, map and script data, and the network protocol payloads.

## stb (vcpkg port, upstream commit `2c980bb`) — direct dependency

- Upstream: <https://github.com/nothings/stb>
- The `stb` vcpkg port installs the headers from commit
  [`2c980bb59875b0d32144a71867fbdebb2f77cd20`](https://github.com/nothings/stb/commit/2c980bb59875b0d32144a71867fbdebb2f77cd20)
  (2026-08-02), whose `LICENSE` is the file stored here.
- SPDX: dual licensed, "`MIT License OR Unlicense`" — the user may choose either.
- License file: [licenses/stb.txt](licenses/stb.txt) — 2510 bytes, SHA-256
  `bebfe904b14301657e4e5d655c811d51fd31b97c455b9cc2d8600d6bac6cff63`, from
  <https://raw.githubusercontent.com/nothings/stb/2c980bb59875b0d32144a71867fbdebb2f77cd20/LICENSE>;
  identical to the resolved tree in vcpkg's build tree. Both alternatives are in this one file.
- Notice lines, as they appear in upstream `LICENSE` ("This software is available under 2
  licenses -- choose whichever you prefer."):

  > `ALTERNATIVE A - MIT License`
  > `Copyright (c) 2017 Sean Barrett`
  > `ALTERNATIVE B - Public Domain (www.unlicense.org)`

- Note: the vcpkg port metadata records the second alternative as `CC-PDDC`; the upstream file
  resolved for this version labels it the Unlicense / public domain, and both descriptions are
  reproduced above rather than reconciled.
- Used for: image decoding and writing for imported art, thumbnails and atlases
  (`stb_image`, `stb_image_write`).

## PicoSHA2 1.0.1 — direct dependency

- Upstream: <https://github.com/okdshin/PicoSHA2>
- SPDX: `MIT`
- License file: [licenses/picosha2.txt](licenses/picosha2.txt) — 1064 bytes, SHA-256
  `6c30eb1f37554ec4199cb82a8c86d9e7a852da78a757832bebb03ac9ddc44ff1`, from
  the `LICENSE` of tag `v1.0.1` resolved by vcpkg; identical to the port's
  `share/picosha2/copyright`.
- Copyright line, as it appears in `LICENSE`:

  > `Copyright (c) 2017 okdshin`

- Used for: SHA-256 hashing of challenge data and cached model files
  (`engine/src/core/sha256.cpp`, header-only `picosha2.h`).

## spdlog 1.17.0 — direct dependency

- Upstream: <https://github.com/gabime/spdlog>
- SPDX: `MIT`
- License file: [licenses/spdlog.txt](licenses/spdlog.txt) — 1323 bytes, SHA-256
  `d678c20826e1392578508e1c78649a1e3c31bda05ef4388d967dbd654461b140`, from
  the `LICENSE` of tag `v1.17.0` resolved by vcpkg; identical to the port's
  `share/spdlog/copyright`.
- Copyright line, as it appears in `LICENSE`:

  > `Copyright (c) 2016 - present, Gabi Melman and spdlog contributors.`

- Used for: console and log-file records of the engine logger
  (`engine/src/core/log_state.cpp`), linked without the external `fmt` feature
  (`SPDLOG_USE_STD_FORMAT`).

## cpp-base64 V2.rc.08 — direct dependency

- Upstream: <https://github.com/ReneNyffenegger/cpp-base64/>
- SPDX: none — the upstream `LICENSE` is a bespoke three-clause permissive text,
  not mapped to an SPDX identifier.
- License file: [licenses/cpp-base64.txt](licenses/cpp-base64.txt) — 1191 bytes,
  SHA-256 `aa85a4b425bd0ffe295c08efddc253296c50afdabb39b8fe3f1ece0325266b2a`,
  from the `LICENSE` of tag `V2.rc.08` resolved by vcpkg; identical to the
  port's `share/cpp-base64/copyright`.
- Copyright line, as it appears in `LICENSE`:

  > `Copyright © 2004-2017 by René Nyffenegger`

- Used for: base64 encoding and decoding of online API payloads
  (`engine/src/online/base64.cpp`, compiling the port's `base64.cpp`).

## utf8cpp 4.2.1 — direct dependency

- Upstream: <https://github.com/nemtrif/utfcpp>
- SPDX: `BSL-1.0`
- License file: [licenses/utfcpp.txt](licenses/utfcpp.txt) — 1338 bytes, SHA-256
  `C9BFF75738922193E67FA726FA225535870D2AA1059F91452C411736284AD566`, from
  <https://raw.githubusercontent.com/nemtrif/utfcpp/v4.2.1/LICENSE> (tag `v4.2.1`); identical to
  the resolved tree in vcpkg's build tree.
- Copyright: the stored `LICENSE` is the bare Boost Software License text and carries no
  copyright line; the copyright statement sits in the headers instead, e.g. `utf8.h` opens with

  > `// Copyright 2006 Nemanja Trifunovic`

- Byte-identical to [licenses/catch2.txt](licenses/catch2.txt): both components publish the same
  Boost Software License 1.0 text, and the two files are kept apart because each names its own
  component.
- Used for: UTF-8 decoding, validation and iteration in the text layer, replacing the hand-written
  code-point walkers.

## scope-guard 1.1.0 — direct dependency

- Upstream: <https://github.com/ricab/scope_guard>
- SPDX: `Unlicense` (public-domain dedication)
- License file: [licenses/scope-guard.txt](licenses/scope-guard.txt) — 1210 bytes,
  SHA-256 `88d9b4eb60579c191ec391ca04c16130572d7eedc4a86daa58bf28c6e14c9bcd`,
  from the `LICENSE` of tag `v1.1.0` resolved by vcpkg; identical to the port's
  `share/scope-guard/copyright`.
- Notice line, as it appears in `LICENSE`:

  > `This is free and unencumbered software released into the public domain.`

- Used for: scope-exit cleanup in the OGG encoder, snapshot extraction and
  recording job settlement (`scope_guard.hpp`). Like dr_mp3, the upstream
  dedicates the software to the public domain, so no notice has to travel with
  the binary and its text is excluded from the About screen.

## Mbed TLS 3.6.5 — Android only, transitive (via `curl[mbedtls]`)

- Upstream: <https://github.com/Mbed-TLS/mbedtls>
- SPDX: `Apache-2.0 OR GPL-2.0-or-later` — the project uses it under Apache-2.0, and the stored
  file states the choice and carries both texts.
- License file: [licenses/mbedtls.txt](licenses/mbedtls.txt) — 29852 bytes, SHA-256
  `9B405EF4C89342F5EAE1DD828882F931747F71001CFBA7D114801039B52AD09B`, from
  <https://raw.githubusercontent.com/Mbed-TLS/mbedtls/mbedtls-3.6.5/LICENSE> (tag `mbedtls-3.6.5`),
  which is the version the manifest's baseline resolves.
- Copyright line, as it appears in `LICENSE`:

  > `Copyright The Mbed TLS Contributors`

- Why it is listed although the Windows build does not contain it: the Android target resolves
  curl's TLS feature to this library, and the custom triplet links it as a shared object inside
  the APK, so that distribution must carry its text; it does, compiled into the binary and shown
  by the About screen.
- Used for: TLS for the online speech synthesis, translation and voice enrollment services on
  Android.

## OpenSSL 3.6.5 — Linux only, transitive (via `curl[ssl]`)

- Upstream: <https://www.openssl.org>
- SPDX: `Apache-2.0`
- License file: [licenses/openssl.txt](licenses/openssl.txt) — 10175 bytes, SHA-256
  `7D5450CB2D142651B8AFA315B5F238EFC805DAD827D91BA367D8516BC9D49E7A`, from
  <https://raw.githubusercontent.com/openssl/openssl/openssl-3.6.5/LICENSE.txt> (tag
  `openssl-3.6.5`), which is the version the manifest's baseline resolves.
- Why it is listed although the Windows build does not contain it: outside Windows and Android the
  manifest resolves curl's TLS feature to this library, and the Linux build links it, so its text
  has to travel with that distribution.
- Used for: TLS for the online speech synthesis, translation and voice enrollment services on
  Linux.

---

# 2. Build-time / host tooling (not shipped, not linked into the game)

These run only on the developer machine during `python scripts/build.py`. Their objects are not
part of any redistributed binary, which limits the obligations to attribution.

## glslang 16.4.0 (host feature `tools`)

- Upstream: <https://github.com/KhronosGroup/glslang>
- SPDX recorded by the vcpkg port: none. The upstream file carries `BSD-3-Clause`, `BSD-2-Clause`,
  `MIT`, `Apache-2.0`, `GPL-3.0-or-later WITH Bison-exception-2.2` and an NVIDIA shader-dictionary
  block; this notice summarises that as `BSD-3-Clause AND Apache-2.0`. The About page does not list
  glslang: no license text is embedded for it.
- License file: [licenses/glslang.txt](licenses/glslang.txt) — 54615 bytes, SHA-256
  `17e70c676e1521ff3e4686f04a2053d93a7e28a33be8de7ec37ab0ff72feb677`, from
  <https://raw.githubusercontent.com/KhronosGroup/glslang/16.4.0/LICENSE.txt> (tag `16.4.0`);
  identical to the resolved tree in vcpkg's build tree. The whole composite document is stored,
  including the NVIDIA block, instead of extracting its sections.
- glslang's `LICENSE.txt` is a composite document, not a single license. "The core of
  glslang-proper, minus the preprocessor is licenced as follows", under sections for
  `3-Clause BSD License`, `2-Clause BSD License`, `The MIT License` and
  `APACHE LICENSE, VERSION 2.0`; and "The preprocessor has the core licenses stated above, plus
  additional licences", adding `GPL 3 with special bison exception` and the NVIDIA
  shader-dictionary terms. Deviating from the "Apache-2.0 OR MIT" shorthand, this is what the
  resolved upstream file actually says.
- Copyright lines, as they appear in upstream `LICENSE.txt`:

  > `// Copyright (C) 2015-2018 Google, Inc.`
  > `Copyright (c) 2002, NVIDIA Corporation.`
  > `** Copyright (c) 2014-2016 The Khronos Group Inc.`

- Used for: compiling the GLSL 440 shader masters (engine and inference) to SPIR-V at build time.

## SPIRV-Cross 1.4.363.0 (host)

- Upstream: <https://github.com/KhronosGroup/SPIRV-Cross>
- SPDX: `Apache-2.0` for the project itself, with `LicenseRef-KhronosFreeUse` recorded for the
  bundled `spirv.h`, `spirv.hpp`, `GLSL.std.450.h` headers and `CC-BY-4.0` for its docs
  (`REUSE`/`.reuse/dep5` and `LICENSES/`). The repository also carries an MIT text, so the
  "Apache-2.0 OR MIT" shorthand is satisfied for contributions marked accordingly; this notice
  summarises it as `Apache-2.0`. The About page does not list SPIRV-Cross: no license text is
  embedded for it.
- License file: [licenses/spirv-cross.txt](licenses/spirv-cross.txt) — 30588 bytes, SHA-256
  `777dbb69358a9a240c51f0f0943bf40193f001912c6b52edd124a6dff606d673`, from
  <https://raw.githubusercontent.com/KhronosGroup/SPIRV-Cross/vulkan-sdk-1.4.363.0/LICENSE>,
  <https://raw.githubusercontent.com/KhronosGroup/SPIRV-Cross/vulkan-sdk-1.4.363.0/LICENSES/CC-BY-4.0.txt>,
  <https://raw.githubusercontent.com/KhronosGroup/SPIRV-Cross/vulkan-sdk-1.4.363.0/LICENSES/LicenseRef-KhronosFreeUse.txt>
  and
  <https://raw.githubusercontent.com/KhronosGroup/SPIRV-Cross/vulkan-sdk-1.4.363.0/LICENSES/MIT.txt>
  (tag `vulkan-sdk-1.4.363.0`), joined in that order as described above; each part identical to
  the resolved tree in vcpkg's build tree.
- Copyright lines, as they appear in upstream `.reuse/dep5` and `LICENSES/LicenseRef-KhronosFreeUse.txt`
  (upstream `LICENSE` is the bare Apache-2.0 text and carries no copyright line):

  > `Copyright: 2016-2021 The Khronos Group, Inc.`
  > `Copyright (c) 2014-2020 The Khronos Group Inc.`

- Used for: generating HLSL (Shader Model 5.0), GLSL 440 and GLSL ES 310 from SPIR-V at build time.

## SPIRV-Headers 1.4.363.0 — transitive (via SPIRV-Cross, host)

- Upstream: <https://github.com/KhronosGroup/SPIRV-Headers>
- SPDX: per the repository's own `REUSE.toml`, the headers are `MIT` and its Markdown files,
  `WORKSPACE` and `.git**` are `CC-BY-4.0`; the top-level `LICENSE` file expresses the same grant
  in Khronos' "free use" wording. This notice summarises it as `MIT AND CC-BY-4.0`. The About page does not list
  SPIRV-Headers: no license text is embedded for it.
- License file: [licenses/spirv-headers.txt](licenses/spirv-headers.txt) — 23503 bytes, SHA-256
  `ea43b1de38a6f90c488800d66dec1ed671e68cda530266bc96951fb5b6307613`, from
  <https://raw.githubusercontent.com/KhronosGroup/SPIRV-Headers/vulkan-sdk-1.4.363.0/LICENSE> (tag
  `vulkan-sdk-1.4.363.0`); identical to the resolved tree in vcpkg's build tree. That aggregate
  file already contains the CC-BY-4.0 and MIT grant blocks, so it is stored whole rather than
  assembled from `LICENSES/`.
- Copyright lines, as they appear in upstream `LICENSE` and `REUSE.toml`:

  > `Files: All files except for those called out below.`
  > `Copyright (c) 2015-2024 The Khronos Group Inc.`
  > `SPDX-FileCopyrightText = "2014-2024 The Khronos Group, Inc."`

- Deviation from the dependency research: SPIRV-Headers is described in some tooling as
  "Apache-2.0 OR MIT". The resolved upstream tree contains no Apache-2.0 text at all
  (zero matches in its `LICENSE`); its recorded identifiers are `MIT` and `CC-BY-4.0`, plus the
  Khronos free-use wording quoted above. This is stated here as found on disk.
- The `MODIFICATIONS TO THIS FILE MAY MEAN IT NO LONGER ACCURATELY REFLECTS KHRONOS STANDARDS`
  paragraph in the upstream notice applies to these headers and is reproduced in the stored
  Khronos text and this quotation.

## vcpkg and its helper ports

Dependency acquisition and the build environment: `vcpkg` itself is MIT
(<https://github.com/microsoft/vcpkg>), pinned by the manifest baseline
`5cad485d1ddb649c8fa1022bf0b3908555e6e6ba`; its `LICENSE.txt` is
[licenses/vcpkg.txt](licenses/vcpkg.txt) — 1073 bytes, SHA-256
`1ee376fc340e0aa6ad6a3581c94126e741468705096ac92263048a21daa86460`, from
<https://raw.githubusercontent.com/microsoft/vcpkg/5cad485d1ddb649c8fa1022bf0b3908555e6e6ba/LICENSE.txt>.

The helper ports it pulls in for this build (`vcpkg-cmake`, `vcpkg-cmake-config`,
`vcpkg-cmake-get-vars`, `vcpkg-make`, `vcpkg-tool-meson`, `vcpkg-get-python-packages`, and
`gperf`) are vcpkg infrastructure that runs only on the build host. Their individual
license texts ship with their own upstream distributions and are not copied into `licenses/`;
they are neither linked into nor distributed with the game, so their terms are not triggered by
this project's distribution.

## Gradle wrapper (`apps/android/gradlew`, `gradlew.bat`, `gradle/wrapper/gradle-wrapper.jar`)

- Upstream: <https://gradle.org> — license `Apache-2.0`; the version pinned by
  `gradle-wrapper.properties` is Gradle 8.12 (`gradle-8.12-bin.zip`).
- License file: [licenses/gradle.txt](licenses/gradle.txt) — 23622 bytes, SHA-256
  `9536d88ea948603d18e232a13f5958d67807cd80828036b082bff171d2cf0703`, from
  <https://raw.githubusercontent.com/gradle/gradle/v8.12.0/LICENSE> (tag `v8.12.0`). It begins
  with the standard Apache-2.0 text and then appends the notices for software bundled inside
  the Gradle distribution; the whole file is stored.
- Notice line, as it appears in the Gradle distribution's `NOTICE` file:

  > `NOTICE file corresponding to the section 4 d of the Apache License, Version 2.0, in this case for the Gradle distribution.`

- Neither the stored `LICENSE` nor `NOTICE` prints a copyright line naming the holder; the
  holder is Gradle, Inc. per the upstream project. Used only to package the Android build; the
  wrapper is not inside the APK.

## Android Gradle Plugin 8.7.3

- Upstream: <https://developer.android.com/build> — license `Apache-2.0`; declared in
  `apps/android/build.gradle.kts` as `com.android.tools.build:gradle:8.7.3` and resolved from
  Google's Maven repository at build time.
- It runs only inside the Gradle build and is not part of the APK; its license text ships inside
  its own Maven artifact and is not copied into `licenses/`.

## Windows SDK `fxc`

HLSL is precompiled to DXBC at build time with `fxc` from the installed Windows SDK. The SDK is
not a redistributable third-party dependency of this project and no SDK license text is included
here; the generated DXBC is this project's own build output. The About page does not list `fxc`: no license text is bundled for it.

---

# 3. Test-only (not shipped)

## Catch2 3.16.1

- Upstream: <https://github.com/catchorg/Catch2>
- SPDX: `BSL-1.0` (vcpkg port metadata records `BSL-1.0 AND BSD-3-Clause`)
- License file: [licenses/catch2.txt](licenses/catch2.txt) — 1338 bytes, SHA-256
  `c9bff75738922193e67fa726fa225535870d2aa1059f91452c411736284ad566`, from
  <https://raw.githubusercontent.com/catchorg/Catch2/v3.16.1/LICENSE.txt> (tag `v3.16.1`);
  identical to the resolved tree in vcpkg's build tree. It is the standard Boost Software
  License 1.0 text.
- Copyright line: upstream `LICENSE.txt` contains none (the BSL text only), so none is quoted.
  The `BSD-3-Clause` part of the port metadata covers the Kitware `cmake-license` document the port
  also publishes in its `copyright` file, for the CMake modules Catch2 vendors for its own build;
  no such code is compiled into the test binaries, and neither is distributed with the game.
- Used for: unit tests of pure logic in `tests/`, built only when `MANOTETE_BUILD_TESTS` is on; the
  test binaries and Catch2 are not distributed with the game.

---

# 4. Vendored upstream source in this repository

`third_party/sdl3/android/java/org/libsdl/app/` holds 12 `.java` files — SDL 3's official Android
Java support layer (`HIDDevice.java`, `HIDDeviceBLESteamController.java`, `HIDDeviceManager.java`,
`HIDDeviceUSB.java`, `SDL.java`, `SDLActivity.java`, `SDLAudioManager.java`,
`SDLControllerManager.java`, `SDLDummyEdit.java`, `SDLInputConnection.java`,
`SDLSensorManager.java`, `SDLSurface.java`), vendored **unmodified** from SDL 3.4.20's
`android-project/app/src/main/java/org/libsdl/app/` and byte-verified with a diff against the
upstream tree. Provenance is recorded in
[`third_party/sdl3/README.md`](third_party/sdl3/README.md).

- License: the SDL zlib license, [licenses/sdl.txt](licenses/sdl.txt); SPDX `Zlib`.
- Copyright line, as it appears in SDL 3.4.20's `LICENSE.txt`:

  > `Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>`

- The vendored `.java` files carry no per-file copyright or license header of their own; they are
  covered by the SDL distribution notice quoted above, which is reproduced here to satisfy
  restriction 3 of the zlib license.
- These sources are compiled into the shipped Android APK (unlike the Windows/Linux binaries, the
  Android platform layer is built from source).

---

# 5. AI model (downloaded during the build, not in the source tree)

The GGUF file is not part of this repository. `python scripts/build.py --inference` downloads
it from <https://huggingface.co/LaffeyNyaa/manotete> into the gitignored `assets/models`. The
upstream model card is the authoritative source for model details and limitations. The model
is Apache-2.0; a build that carries inference embeds its license text and the About page lists
the model with it, while a build without inference ships no model and embeds no model text:

| Model (file)                            | Upstream                                          | License    | Text                  |
| --------------------------------------- | ------------------------------------------------- | ---------- | --------------------- |
| Hy-MT2-1.8B (`Hy-MT2-1.8B-Q4_K_M.gguf`) | <https://huggingface.co/tencent/Hy-MT2-1.8B-GGUF> | Apache-2.0 | `licenses/hy-mt2.txt` |

- `licenses/hy-mt2.txt` is the `LICENSE.txt` that `tencent/Hy-MT2-1.8B-GGUF` publishes at revision
  `a0c709d9fac510f2c807aa3af52872340dc37a4a`, byte for byte: 11639 bytes, SHA-256
  `A1D52D448F81C584A47C583E19DFAB2D3851C7C84431B07BAEE093C1113ED114`. It carries Tencent's
  preamble and the complete Apache License 2.0, including `Copyright (C) 2026 Tencent. All rights
reserved.`
- The upstream ships no Apache `NOTICE` file, so the model is redistributed under Apache-2.0 §4
  with the license text above and the statements it already contains.
- The GGUF file is a quantization of the upstream weights; the conversion itself changes no
  weights the license governs, and the mirror repository above records the modification.
- Attribution and modification notice for the redistribution of the quantized file are in
  [CREDITS.md](CREDITS.md) and in the mirror's own `NOTICE.md`.

---

# 6. Not third-party work

- **Fonts.** The game bundles no fonts. UI fonts are discovered and registered from the player's
  own device at runtime; those fonts remain under their own licenses on the player's system and
  are not distributed, embedded or re-licensed by this project.
- **Art and audio.** All images, scene art, sprites, music and sound effects shipped in
  `assets/` are this project's own work, except the Octicon-derived repository icon credited in
  section 1. Anything a player imports (sprites, voice samples, thumbnails) is the player's own
  content and stays on the player's machine and, for a hosted session, with the players that
  session shares it with.
- **Game source.** The engine, game, inference, application and script code in this repository is
  this project's own work, licensed AGPL-3.0-or-later; see [LICENSE.txt](LICENSE.txt).

# 7. Open questions recorded as found

- `SPIRV-Headers`: not Apache-2.0 in the resolved tree, contrary to the shorthand; recorded as
  `MIT` + `CC-BY-4.0` + the Khronos free-use wording (section 2).
- `glslang`: not a single dual license; a composite per-directory license document (section 2).
- `stb`: the upstream `LICENSE` says MIT or Unlicense, while vcpkg's port metadata says
  `MIT OR CC-PDDC` (section 1).
- `SDL3`: the `MIT` and `Apache-2.0` parts of the port's identifier come from bundled Khronos
  headers and bundled controller code, not from SDL's own `LICENSE.txt`; the tree also links
  `BSD-3-Clause` YUV conversion code and Sun `fdlibm` code, whose notices are stored as well
  (section 1).
- `curl`: the `BSD-3-Clause` part of the port's identifier comes from helper code in curl's own
  tree that the shipped binaries do not link, while the `ISC` part covers the address-conversion
  helpers that they do (section 1).
- The `vcpkg-*` helper ports and `gperf`: individual license texts were not copied to
  `licenses/`; they are host-only build infrastructure (section 2).
