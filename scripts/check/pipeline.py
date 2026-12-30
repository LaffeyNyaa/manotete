import pathlib

import check.constants
import check.model
import check.rules
import check.source


def scan_repository(root: pathlib.Path) -> check.model._Scan:
    """Run every rule over every C and header file in the repository."""
    entries = check.source.collect(root)
    headers = {rel for rel, _path in entries if rel.endswith(".h")}
    context = check.model._Context(root=root, headers=headers)
    violations: list[check.model._Violation] = []
    checked = 0

    for rel, path in entries:
        suffix = path.suffix.lower()

        if suffix in check.constants.CPP_SUFFIXES:
            violations.append(
                check.model._Violation(
                    rel,
                    1,
                    "cpp-residue",
                    "C++ source file is not allowed",
                )
            )

            continue

        if suffix not in check.constants.C_SUFFIXES:
            continue

        source = check.source.load(rel, path)

        if source is None:
            continue

        checked += 1
        violations.extend(check.rules.evaluate(source, context))

    violations.sort(key=lambda item: (item.path, item.line, item.rule, item.message))
    return check.model._Scan(violations=violations, files_checked=checked)
