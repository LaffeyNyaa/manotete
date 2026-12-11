import hashlib
import json
import os
import pathlib
import subprocess

import lint.model


def digest_bytes(data: bytes) -> str:
    """Return a short digest of raw bytes."""
    return hashlib.sha256(data).hexdigest()[:32]


def digest_file(path: pathlib.Path) -> str:
    """Return a short digest of a file, or a marker when it cannot be read."""
    try:
        return digest_bytes(path.read_bytes())
    except OSError:
        return "unreadable"


def digest_deps(paths: list[str], seen: dict[str, str]) -> str:
    """Return one digest covering every dependency file's identity and content."""
    hasher = hashlib.sha256()

    for raw in sorted(os.path.normcase(path) for path in paths):
        digest = seen.get(raw) or digest_file(pathlib.Path(raw))
        seen[raw] = digest
        hasher.update(raw.encode("utf-8", errors="replace"))
        hasher.update(digest.encode("ascii"))

    return hasher.hexdigest()[:32]


def tool_version(tool: str) -> str:
    """Return the version banner of a clang tool, for cache invalidation."""
    result = subprocess.run(
        [tool, "--version"],
        check=False,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )

    return result.stdout + result.stderr


def load(path: pathlib.Path) -> dict:
    """Return the stored cache, or an empty one when it is missing or foreign."""
    try:
        data = json.loads(path.read_bytes().decode("utf-8"))
    except (OSError, ValueError):
        return {}

    if not isinstance(data, dict) or data.get("format") != 1:
        return {}

    return data


def save(path: pathlib.Path, tidy_version: str, config: str, files: dict) -> None:
    """Persist the unit results keyed by their environment fingerprints."""
    path.parent.mkdir(parents=True, exist_ok=True)

    payload = {
        "format": 1,
        "tidy": tidy_version,
        "config": config,
        "files": files,
    }

    path.write_text(json.dumps(payload), encoding="utf-8")


def finding_to_json(finding: lint.model.Finding) -> list:
    """Serialize one finding for the cache file."""
    return [
        finding.path.as_posix(),
        finding.line,
        finding.column,
        finding.level,
        finding.message,
    ]


def finding_from_json(raw: list) -> lint.model.Finding:
    """Rebuild one finding from its cached form."""
    return lint.model.Finding(
        pathlib.Path(raw[0]), int(raw[1]), int(raw[2]), str(raw[3]), str(raw[4])
    )
