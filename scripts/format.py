#!/usr/bin/env python3
"""Format C, shader, CMake, JSON, Markdown, YAML and Python sources.

Usage:
    python scripts/format.py

Must be run from the repository root; there are no command-line arguments. One
run formats clang-format targets (C sources), cmake-format targets
(CMakeLists.txt and ``*.cmake``), black targets (``*.py``) and prettier targets
(``*.json``, ``*.md``, ``*.yaml`` and ``*.yml``), and every group that is not
pure data additionally gets a blank-line pass that surrounds multi-line
statements. Shader sources (``*.vert``, ``*.frag`` and ``*.comp``) get that pass
alone, using the C rules, because clang-format is not a shader formatter.
Python files go to black first and the blank-line pass runs last, because black
deletes the blank line between a decorator and its ``class``; applying the pass
afterwards is what keeps a run idempotent. Prettier runs one invocation per
parser with every option on the command line and its output is kept verbatim,
because the remaining prettier targets hold data instead of statements. A final
stage guarantees that every text file in the repository ends with exactly one
line feed.
Explicit config files are passed to clang-format and cmake-format.
Prints one line per listed file, then the ``skipped`` / ``formatted`` /
``failed`` / ``unchanged`` / ``newline`` counters, where ``newline`` counts the
files whose only change came from the final stage, and finally runs the source
conformance check. Exits 1 when any file failed or the check reports
violations, otherwise 0.
"""

import format.cli

if __name__ == "__main__":
    exit(format.cli.main())
