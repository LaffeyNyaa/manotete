import json
import os
import pathlib
import sys

import lint.common
import lint.constants


def database_candidates(
    root: pathlib.Path, requested: str | None
) -> list[pathlib.Path]:
    """Return build directories holding a database, newest first."""
    if requested:
        build_dir = pathlib.Path(requested)

        if not build_dir.is_absolute():
            build_dir = root / build_dir

        if not (build_dir / lint.constants.DATABASE).is_file():
            sys.stderr.write(
                f"error: {lint.constants.DATABASE} not found in {build_dir.as_posix()}.\n"
            )

            sys.stderr.write(
                "       Pass an existing build directory, or build first.\n"
            )

            sys.exit(1)

        return [build_dir]

    pattern = f"*/{lint.constants.DATABASE}"
    databases = list((root / lint.constants.BUILD_DIR).glob(pattern))

    if not databases:
        sys.stderr.write(
            f"error: no {lint.constants.DATABASE} found under {lint.constants.BUILD_DIR}.\n"
        )

        sys.stderr.write("       Run scripts/build.py first.\n")
        sys.exit(1)

    return sorted(
        {path.parent for path in databases},
        key=lambda d: os.path.getmtime(d / lint.constants.DATABASE),
        reverse=True,
    )


def collect_entries(
    root: pathlib.Path, build_dir: pathlib.Path
) -> tuple[list[tuple[pathlib.Path, dict]], int]:
    """Return the project units of the database and the entries it folds."""
    path = build_dir / lint.constants.DATABASE
    entries = json.loads(path.read_bytes().decode("utf-8-sig"))
    units: list[tuple[pathlib.Path, dict]] = []
    seen: set[pathlib.Path] = set()
    project_entries = 0

    for entry in entries:
        relative = lint.common.project_relative(root, str(entry.get("file", "")))

        if (
            relative is None
            or not relative.parts
            or relative.parts[0] not in lint.constants.SOURCE_ROOTS
            or relative.suffix not in lint.constants.SOURCE_SUFFIXES
            or not (root / relative).is_file()
        ):
            continue

        project_entries += 1

        if relative not in seen:
            seen.add(relative)
            units.append((relative, entry))

    # Only a project source the database lists more than once (one entry per
    # target or configuration) counts as folded away; third-party and
    # generated entries were never candidates, and adding them inflated the
    # report's skipped counter into the thousands.
    return units, project_entries - len(units)
