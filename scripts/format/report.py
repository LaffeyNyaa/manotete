import pathlib

import format.common
import format.model


def _candidates(targets: format.model._Targets) -> list[pathlib.Path]:
    """Return every file the run may have touched, for the final comparison."""
    candidates: set[pathlib.Path] = set(targets.text)

    for files in targets.groups():
        candidates.update(files)

    return sorted(candidates)


def _classify(
    candidates: list[pathlib.Path],
    before: dict[pathlib.Path, bytes],
    before_newline: dict[pathlib.Path, bytes],
    final: dict[pathlib.Path, bytes],
    failed: list[pathlib.Path],
) -> tuple[list[pathlib.Path], list[pathlib.Path], list[pathlib.Path]]:
    """Split the candidates into formatted, unchanged and newline-only files."""
    listed: list[pathlib.Path] = []
    unchanged: list[pathlib.Path] = []
    newline: list[pathlib.Path] = []
    broken = set(failed)

    for path in candidates:
        if path in broken:
            continue

        current = final.get(path)
        original = before.get(path)

        if current is None or original is None or current == original:
            unchanged.append(path)
            continue

        listed.append(path)

        if before_newline.get(path) == original:
            newline.append(path)

    return listed, unchanged, newline


def report(
    listed: list[pathlib.Path],
    unchanged: list[pathlib.Path],
    failed: list[pathlib.Path],
    newline: list[pathlib.Path],
    skipped: int,
    root: pathlib.Path,
) -> None:
    """Print the file list, then the counters."""
    listed_label = "[formatted]"
    failed_label = "[failed]"

    label_width = max(len(listed_label), len(failed_label))

    lines = [
        f"{listed_label:<{label_width}} {format.common._relative(path, root)}"
        for path in sorted(listed)
    ]

    lines += [
        f"{failed_label:<{label_width}} {format.common._relative(path, root)}"
        for path in sorted(failed)
    ]

    counters = [
        ("skipped", skipped),
        ("formatted", len(listed)),
        ("failed", len(failed)),
        ("unchanged", len(unchanged)),
        ("newline", len(newline)),
    ]

    counter_width = max(len(name) for name, _value in counters)

    if lines:
        print("\n".join(lines))
        print()

    for name, value in counters:
        print(f"{name:<{counter_width}}: {value} file(s)")
