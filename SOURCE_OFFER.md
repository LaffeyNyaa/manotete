# Source Offer

This file lives in the repository root. No package carries separate license files: the desktop
archives and the Android APK alike compile the texts of the components that ship inside each binary
into it, where the `About the Game` screen shows them, together with this file's text as its own
`Source Offer` document (its Markdown folded away while drawing). This file records where the
complete corresponding source of what the shipped binaries contain can be obtained, and the written
offer that the project's license requires.

## 1. This project (GNU AGPL-3.0-or-later)

The complete corresponding source of Manotete, in the form preferred for making changes to it, is
the repository the game was built from:

- Project: <https://github.com/LaffeyNyaa/manotete>
- The shipped version is the commit the game's `About the Game` page prints (equivalently, the tag
  whose name matches that version); that same commit is the one the binary was built from.
- Building it requires nothing beyond what the repository documents: `cmake -P scripts/Build.cmake`
  plus the toolchain, vcpkg and model download described in `README.md` and `AGENTS.md`. The build
  script fetches every third-party library from the pinned vcpkg baseline recorded in `vcpkg.json`
  and the translation model from the mirror below, so the repository is self-sufficient apart from
  those public downloads. Binary assets travel through Git LFS, so after checking out the tag run
  `git lfs pull` to resolve them to their real files; GitHub's automatic tag archives carry LFS
  pointer texts instead.

Section 6 of the AGPL allows distributing the object code either alongside the corresponding source
or with a written offer. This project takes the second path, and additionally publishes the source
at the URL above:

> Written offer, valid for at least three years from the date the binary was distributed: anyone
> who received this binary from us may obtain the complete corresponding source code of Manotete,
> on a physical medium or by download, by opening an issue at
> <https://github.com/LaffeyNyaa/manotete/issues> naming the version shown on the game's
> `About the Game` page. We will answer with an archive of that version's tracked files with their
> Git LFS contents resolved to real files.

## 2. Other third-party parts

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
