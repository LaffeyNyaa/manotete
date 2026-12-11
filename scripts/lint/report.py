import pathlib

import lint.model


def report(
    findings: list[lint.model.Finding],
    failed: list[tuple[pathlib.Path, str]],
    checked: int,
    cached: int,
    skipped: int,
) -> None:
    """Print one line per finding and failure, then the counters."""
    label_width = max(len("[warning]"), len("[error]"), len("[failed]"))

    lines = [
        f"{finding.label():<{label_width}} {finding.text()}" for finding in findings
    ]

    lines += [
        f"{'[failed]':<{label_width}} {source.as_posix()}"
        + (f": {note}" if note else "")
        for source, note in sorted(failed)
    ]

    counters = [
        ("checked", f"{checked} file(s)"),
        ("cached", f"{cached} file(s)"),
        ("skipped", f"{skipped} file(s)"),
        ("warned", f"{len({finding.path for finding in findings})} file(s)"),
        ("failed", f"{len(failed)} file(s)"),
        ("warnings", f"{len(findings)}"),
    ]

    counter_width = max(len(name) for name, _value in counters)

    if lines:
        print("\n".join(lines))
        print()

    for name, value in counters:
        print(f"{name:<{counter_width}}: {value}")
