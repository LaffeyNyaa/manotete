import pathlib
import subprocess
import sys


def _quote(arg: str) -> str:
    """Quote an argument for copy-paste if it contains whitespace."""
    return f'"{arg}"' if (" " in arg or "\t" in arg) else arg


def format_duration(seconds: float) -> str:
    """Render an elapsed time as a short human-readable string."""
    if seconds < 60.0:
        return f"{seconds:.2f}s"

    minutes = int(seconds // 60)
    return f"{minutes}m {seconds - minutes * 60:.2f}s"


def _execution_error(command: list[str], error: OSError) -> str:
    """Render a missing or unrunnable tool as the exact user-facing message."""
    tool = str(command[0]) if command else "the command"

    if isinstance(error, FileNotFoundError):
        return (
            f"error: {tool} not found in PATH.\n"
            "       Install it and add it to PATH.\n"
        )

    return f"error: could not run {tool}: {error}\n"


def run(
    command: list[str], cwd: pathlib.Path, env: dict[str, str] | None = None
) -> int:
    """Print and execute a command, returning its exit code."""
    print("+ " + " ".join(_quote(str(c)) for c in command))

    try:
        result = subprocess.run(command, cwd=cwd, check=False, env=env)
    except OSError as error:
        sys.stderr.write(_execution_error(command, error))
        raise SystemExit(1) from error

    return result.returncode


def capture(command: list[str], cwd: pathlib.Path) -> tuple[int, str]:
    """Run a command and capture its combined output."""
    try:
        result = subprocess.run(command, cwd=cwd, check=False, capture_output=True)
    except OSError as error:
        sys.stderr.write(_execution_error(command, error))
        raise SystemExit(1) from error

    stdout = (result.stdout or b"").decode("utf-8", errors="replace")
    stderr = (result.stderr or b"").decode("utf-8", errors="replace")
    return result.returncode, stdout + stderr
