#!/usr/bin/env python3
"""Run clang-tidy over the project's own sources and report only their findings.

Usage:
    python scripts/lint.py [build-dir] [--paths GLOB...] [--all] [-j N]
                           [--refactor-rules]

Must be run from the repository root. The checks come from the ``.clang-tidy``
file at the root, so the script itself passes none. With no argument the newest
``compile_commands.json`` under ``build`` that lists project sources is used; a
build directory may be given instead. Every C/C++ source the database lists
under ``apps``, ``engine``, ``game``, ``inference`` or ``tests`` is analyzed as
its own translation unit in parallel; other database entries are only counted
as skipped. ``--paths`` narrows the run to path prefixes or globs, and ``--all``
forces re-analysis. A header is covered through the units that include it, and
a header diagnostic repeated by several units prints once. Diagnostics reported
outside those roots, such as third-party or generated files, are dropped, and
so are notes and source echoes: each surviving finding is a single
``[warning]`` or ``[error]`` line. A clean run prints no lines at all, and both
kinds of run end with the ``checked`` / ``cached`` / ``skipped`` / ``warned`` /
``failed`` / ``warnings`` counters and the elapsed time, where ``failed``
counts units whose clang-tidy run errored without a project-code diagnostic to
show. The optional ``--refactor-rules`` flag additionally runs
``scripts/check_refactor_rules.py --fail-on all`` after the tidy report, leaving
the default run untouched. Results are cached in ``build/lint-cache`` and reused only while the
source, its exact include set (mapped with clang-scan-deps), its compile
command, the root configuration and the clang-tidy version all agree; without
clang-scan-deps nothing is reused. A missing clang-tidy, a missing compilation
database and any printed finding all exit 1.
"""

import lint.cli

if __name__ == "__main__":
    exit(lint.cli.main())
