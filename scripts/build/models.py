import hashlib
import pathlib
import sys

import common.process

MODEL_NAMES = ("Hy-MT2-1.8B-Q4_K_M.gguf",)

MODEL_URL = "https://huggingface.co/LaffeyNyaa/manotete/resolve/main/{}?download=true"

# Known-good digests: a mirror or CDN that serves altered bytes must fail the
# build instead of silently shipping a poisoned model. Bump a digest only
# after verifying the replacement against the upstream publication.
MODEL_SHA256 = {
    "Hy-MT2-1.8B-Q4_K_M.gguf": "dc5f44fcf1fa496ee7ad725982c0c8c553a4de00259b53af84c4b89fb0c06699",
}


def _sha256(path: pathlib.Path) -> str:
    """Stream a whole file through sha256; the models are far too big to read."""
    hasher = hashlib.sha256()

    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            hasher.update(block)

    return hasher.hexdigest()


def _download_command(url: str, path: pathlib.Path) -> list[str]:
    """Build one resumable curl command; curl applies its own proxy configuration."""
    return [
        "curl",
        "--fail",
        "--location",
        "--retry",
        "3",
        "--continue-at",
        "-",
        "--output",
        str(path),
        url,
    ]


def ensure_models(root: pathlib.Path) -> int:
    """Fetch the GGUF models missing from the gitignored assets/models directory."""
    directory = root / "assets" / "models"
    missing = [name for name in MODEL_NAMES if not (directory / name).is_file()]

    if not missing:
        print(f"models: {len(MODEL_NAMES)} files already present in {directory}")
        return 0

    directory.mkdir(parents=True, exist_ok=True)

    for name in missing:
        path = directory / name
        command = _download_command(MODEL_URL.format(name), path)
        code = common.process.run(command, root)

        if code != 0:
            sys.stderr.write(
                f"error: failed to download {name} from HuggingFace (exit {code}).\n"
                "       When the network needs a proxy, set HTTP_PROXY/HTTPS_PROXY.\n"
            )

            return 1

        if not path.is_file():
            sys.stderr.write(f"error: download of {name} produced no file at {path}.\n")
            return 1

        expected = MODEL_SHA256.get(name)

        if expected is None:
            sys.stderr.write(
                f"error: no pinned sha256 for {name}; add it to MODEL_SHA256.\n"
            )

            return 1

        if _sha256(path) != expected:
            path.unlink(missing_ok=True)

            sys.stderr.write(
                f"error: the downloaded {name} does not match its pinned sha256;\n"
                "       the copy was removed so the next build re-fetches it.\n"
                "       If it keeps failing, the file changed upstream: verify the\n"
                "       new bytes and update MODEL_SHA256 here.\n"
            )

            return 1

    print(f"models: downloaded {len(missing)} file(s) into {directory}")
    return 0
