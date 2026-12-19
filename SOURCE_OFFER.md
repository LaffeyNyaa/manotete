# Source Offer

This file lives in the repository root. No package carries separate license files: the desktop
archives and the Android APK alike compile the texts of the components that ship inside each binary
into it, where the `About the Game` screen shows them, together with this file's text as its own
`Source Offer` document (its Markdown folded away while drawing), and the complete corresponding
source is published with each release as the release's `manotete-<version>-source.tar.xz` archive
asset, carrying the tagged commit's tracked files with their Git LFS contents resolved to real
files. This file records where the complete corresponding source of what the shipped binaries
contain can be obtained, and the written offer that the licenses of those parts require.

## 1. This project (GNU AGPL-3.0-or-later)

The complete corresponding source of Manotete, in the form preferred for making changes to it, is
the repository the game was built from:

- Project: <https://github.com/LaffeyNyaa/manotete>
- The shipped version is the commit the game's `About the Game` page prints (equivalently, the tag
  whose name matches that version); that same commit is the one the binary was built from.
- Building it requires nothing beyond what the repository documents: `python scripts/build.py`
  plus the toolchain, vcpkg and model download described in `README.md` and `AGENTS.md`. The build
  script fetches every third-party library from the pinned vcpkg baseline recorded in `vcpkg.json`
  and the translation model from the mirror below, so the repository is self-sufficient apart from
  those public downloads.

Section 6 of the AGPL allows distributing the object code either alongside the corresponding source
or with a written offer. This project takes the second path, and additionally publishes the source
at the URL above:

> Written offer, valid for at least three years from the date the binary was distributed: anyone
> who received this binary from us may obtain the complete corresponding source code of Manotete,
> on a physical medium or by download, by opening an issue at
> <https://github.com/LaffeyNyaa/manotete/issues> naming the version shown on the game's
> `About the Game` page. We will answer with the source archive of exactly that version.

## 2. LAME 3.100 as compiled here (LGPL-2.0-only)

LAME is linked statically into the desktop binaries. LGPL-2.0 §6 allows that only if one of its
four options is taken; this project takes option (b), the written offer, which promises the
materials of option (a) on request: the Library's complete machine-readable source including the
changes used here, plus the `work that uses the Library` — our own source, offered in section 1
above.

- Upstream release: LAME 3.100, `lame-3.100.tar.gz` from the SourceForge `lame` project
  (<https://lame.sourceforge.io>), the same tarball the vcpkg port downloads.
- The five patches applied to that tarball: the four of the vcpkg port published at the baseline
  pinned in `vcpkg.json` — `00001-msvc-upgrade-solution-up-to-vc11.patch`,
  `add-macos-universal-config.patch`, `fix-mingw-w64-compatibility.patch` and
  `remove_lame_init_old_from_symbol_list.patch` — plus the project's own
  `remove-decode-on-the-fly.patch`, which keeps LAME's unused mpglib decoder out of the Windows
  build.
- The exact baseline commit is `5cad485d1ddb649c8fa1022bf0b3908555e6e6ba`, so the patched tree can
  be reproduced byte for byte from the port directory at
  <https://github.com/microsoft/vcpkg/tree/5cad485d1ddb649c8fa1022bf0b3908555e6e6ba/ports/mp3lame>
  together with the project's overlay port under `cmake/overlay-ports/mp3lame` in the repository
  of section 1.

> Written offer, valid for at least three years from the date the binary was distributed: anyone
> who received a binary that links LAME from us may obtain the complete machine-readable source of
> LAME 3.100 as compiled here — the upstream tarball plus the five patches above, or the resulting
> patched tree — by opening an issue at
> <https://github.com/LaffeyNyaa/manotete/issues>. We will answer with an archive of it.

Relinking is possible without asking for anything: the project builds from source with
`python scripts/build.py`, which compiles the patched LAME from the same tarball and links it into
the game, so a modified LAME can be substituted by rebuilding.

## 3. Other third-party parts

The remaining linked libraries are permissively licensed (zlib, BSD-3-Clause, MIT, Apache-2.0,
`curl`, Unlicense); their texts live in [`licenses/`](licenses/), and the `About the Game` page of each
build shows those of the libraries that ship inside it and require a notice, which is what those
licenses ask for. Their sources are the upstream projects named in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) at the versions recorded there: every one is
reachable from the vcpkg baseline pinned in `vcpkg.json` except the dr_mp3 decoder header, vendored
verbatim under `third_party/dr_mp3/` from the upstream commit recorded there.

The AI model is not part of this project's source; it is a quantized copy of the upstream weights
published at <https://huggingface.co/LaffeyNyaa/manotete>, whose model card and `NOTICE.md`
carry the modification notice and point back to the upstream repository named in
[CREDITS.md](CREDITS.md).
