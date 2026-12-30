#!/usr/bin/env python3
"""Check C and header sources against the repository's mechanical rules.

Usage:
    python scripts/check.py
    python scripts/check.py --self-test

With no arguments the script walks the repository from the current directory,
skipping third_party, build, assets, generated directories and gitignored
paths, and reports every violation as ``file:line: rule: message``. It prints
a per-rule summary and exits 1 when any violation is found, otherwise it prints
the count of checked files and exits 0. ``--self-test`` generates compliant
and violating samples in a temporary directory and verifies that every rule
passes the compliant ones and detects the violating ones. Must be run from the
repository root.
"""

import check.cli

if __name__ == "__main__":
    exit(check.cli.main())
