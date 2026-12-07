import pathlib
import sys

REQUIRED_FILES = ("CMakeLists.txt", "vcpkg.json")


def repository_root() -> pathlib.Path:
    """Return the current working directory, treated as the repository root."""
    return pathlib.Path.cwd()


def require_repository_root(root: pathlib.Path) -> None:
    """Exit with status 1 if the mandatory repo files are missing."""
    for required in REQUIRED_FILES:
        if not (root / required).is_file():
            sys.stderr.write(f"error: {required} not found in the current directory.\n")

            sys.stderr.write("       Run this script from the repository root.\n")
            sys.exit(1)
