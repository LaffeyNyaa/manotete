import pathlib
import subprocess

import lint.common
import lint.constants
import lint.model


def _parse_findings(output: str, root: pathlib.Path) -> list[lint.model.Finding]:
    """Keep only project-code diagnostics, with repository-relative paths."""
    findings: list[lint.model.Finding] = []

    for line in output.splitlines():
        match = lint.constants.DIAGNOSTIC_PATTERN.match(line)

        if match is None:
            continue

        raw, number, column, level, message = match.groups()
        relative = lint.common.project_relative(root, raw.strip('" '))

        if relative is None or not relative.parts:
            continue

        if relative.parts[0] not in lint.constants.SOURCE_ROOTS:
            continue

        findings.append(
            lint.model.Finding(
                relative, int(number), int(column), level, message.strip()
            )
        )

    return findings


def _failure_note(output: str) -> str:
    """Return the first error-looking line so a failed unit is explainable."""
    for line in output.splitlines():
        if ": error: " in line or line.startswith("error:"):
            return line.strip()[: lint.constants.FAILURE_LINE_LIMIT]

    for line in output.splitlines():
        if line.strip():
            return line.strip()[: lint.constants.FAILURE_LINE_LIMIT]

    return ""


def analyze(
    root: pathlib.Path, build_dir: pathlib.Path, source: pathlib.Path
) -> lint.model.UnitResult:
    """Run clang-tidy over one translation unit and keep its project findings."""
    command = [
        lint.constants.CLANG_TIDY,
        str(source),
        "-p",
        str(build_dir),
        "--quiet",
    ]

    try:
        result = subprocess.run(
            command,
            cwd=root,
            check=False,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
    except OSError as error:
        return lint.model.UnitResult(source, 1, [], str(error))

    output = result.stdout + result.stderr
    findings = _parse_findings(output, root)
    failure = _failure_note(output) if result.returncode != 0 else ""

    return lint.model.UnitResult(source, result.returncode, findings, failure)
