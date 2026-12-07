import pathlib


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


def _relative(path: pathlib.Path, root: pathlib.Path) -> str:
    """Return ``path`` relative to ``root`` in POSIX form."""
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()
