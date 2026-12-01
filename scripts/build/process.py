from __future__ import annotations
from pathlib import Path
from subprocess import run as subprocess_run


def _quote(arg: str) -> str:
    """Quote an argument for copy-paste if it contains whitespace."""
    return f'"{arg}"' if (" " in arg or "\t" in arg) else arg


def _format_duration(seconds: float) -> str:
    """Render an elapsed time as a short human-readable string."""
    if seconds < 60.0:
        return f"{seconds:.2f}s"

    minutes = int(seconds // 60)
    return f"{minutes}m {seconds - minutes * 60:.2f}s"


def run(command: list[str], cwd: Path, env: dict[str, str] | None = None) -> int:
    """Print and execute a command, returning its exit code."""
    print("+ " + " ".join(_quote(str(c)) for c in command))
    result = subprocess_run(command, cwd=cwd, check=False, env=env)
    return result.returncode


def capture(command: list[str], cwd: Path) -> tuple[int, str]:
    """Run a command and capture its combined output."""
    result = subprocess_run(command, cwd=cwd, check=False, capture_output=True)
    stdout = (result.stdout or b"").decode("utf-8", errors="replace")
    stderr = (result.stderr or b"").decode("utf-8", errors="replace")
    return result.returncode, stdout + stderr
