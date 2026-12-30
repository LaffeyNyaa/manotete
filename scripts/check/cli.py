import collections
import pathlib
import sys

import check.model
import check.pipeline
import check.self_test
import common.paths


def main() -> int:
    """Run the source check or its self-test."""
    arguments = sys.argv[1:]

    if arguments == ["--self-test"]:
        return check.self_test.run()

    if arguments:
        sys.stderr.write("usage: python scripts/check.py [--self-test]\n")
        return 2

    root = common.paths.repository_root()
    common.paths.require_repository_root(root)
    return check_repository(root)


def check_repository(root: pathlib.Path) -> int:
    """Scan ``root``, print every violation and a summary, and return the code."""
    scan = check.pipeline.scan_repository(root)
    report(scan)
    return 1 if scan.violations else 0


def report(scan: check.model._Scan) -> None:
    """Print violations in file order followed by their per-rule counts."""
    for violation in scan.violations:
        print(
            f"{violation.path}:{violation.line}: "
            f"{violation.rule}: {violation.message}"
        )

    if not scan.violations:
        print(f"check: {scan.files_checked} file(s) checked, no violations.")
        return

    counts = collections.Counter(item.rule for item in scan.violations)
    print()
    print(f"check: {len(scan.violations)} violation(s) in {scan.files_checked} file(s)")

    for rule, count in sorted(counts.items()):
        print(f"  {rule}: {count}")
