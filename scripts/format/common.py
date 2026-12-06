import pathlib
import sys


def _format_duration(seconds: float) -> str:
    """Render an elapsed time as a short human-readable string."""
    if seconds < 60.0:
        return f"{seconds:.2f}s"

    minutes = int(seconds // 60)
    return f"{minutes}m {seconds - minutes * 60:.2f}s"


def repository_root() -> pathlib.Path:
    """Return the current working directory, treated as the repository root."""
    return pathlib.Path.cwd()


def require_repository_root(root: pathlib.Path) -> None:
    """Exit with status 1 if the mandatory repo files are missing."""
    if not (root / "CMakeLists.txt").is_file():
        sys.stderr.write("error: CMakeLists.txt not found in the current directory.\n")
        sys.stderr.write("       Run this script from the repository root.\n")
        sys.exit(1)

    if not (root / "vcpkg.json").is_file():
        sys.stderr.write("error: vcpkg.json not found in the current directory.\n")
        sys.stderr.write("       Run this script from the repository root.\n")
        sys.exit(1)


def fix_final_newline(path: pathlib.Path) -> None:
    """Rewrite ``path`` so it ends with exactly one line feed and nothing else."""
    data = path.read_bytes()
    formatted = _fix_final_newline_data(data)

    if formatted != data:
        path.write_bytes(formatted)


def _fix_final_newline_data(data: bytes) -> bytes:
    """Return ``data`` rewritten to end with exactly one dominant terminator."""
    if not data:
        return data

    text = data.decode("utf-8")
    lines = text.split("\n")

    while lines and not lines[-1].strip():
        lines.pop()

    if lines:
        # The terminator is appended again below, so a carried-over CR must go.
        lines[-1] = lines[-1].rstrip("\r")

    formatted = "\n".join(lines) + _dominant_terminator(text)

    return formatted.encode("utf-8")


def _dominant_terminator(text: str) -> str:
    """Return the line terminator the file already uses more than the other."""
    crlf = text.count("\r\n")
    return "\r\n" if crlf > text.count("\n") - crlf else "\n"


def _read_bytes(path: pathlib.Path) -> bytes | None:
    """Return ``path``'s content, or ``None`` when it cannot be read."""
    try:
        return path.read_bytes()
    except OSError:
        return None


def _relative(path: pathlib.Path, root: pathlib.Path) -> str:
    """Return ``path`` relative to ``root`` in POSIX form."""
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()
