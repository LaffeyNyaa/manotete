import pathlib

import lint.constants


def project_relative(root: pathlib.Path, raw: str) -> pathlib.Path | None:
    """Return ``raw`` relative to ``root``, or None unless it lies inside it."""
    if not raw:
        return None

    path = pathlib.Path(raw)

    if not path.is_absolute():
        path = root / path

    try:
        return path.resolve().relative_to(root)
    except ValueError:
        return None


def is_project_file(root: pathlib.Path, raw: str) -> bool:
    """Return whether a diagnostic path names a file the project owns."""
    relative = project_relative(root, raw)

    if relative is None or not relative.parts:
        return False

    return relative.parts[0] in lint.constants.SOURCE_ROOTS
