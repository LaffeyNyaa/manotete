import pathlib
import sys

import build.environment
import common.process

MODEL_NAMES = (
    "Qwen3-TTS-12Hz-0.6B-Base-Q4_K_M.gguf",
    "mmproj-Qwen3-TTS-12Hz-0.6B-Base-Q4_K_M.gguf",
    "Hy-MT2-1.8B-Q4_K_M.gguf",
)

MODEL_URL = "https://huggingface.co/LaffeyNyaa/manotete/resolve/main/{}?download=true"


def _download_command(url: str, path: pathlib.Path, proxy: str) -> list[str]:
    """Build one resumable curl command for a single model file."""
    command = [
        "curl",
        "--fail",
        "--location",
        "--retry",
        "3",
        "--continue-at",
        "-",
        "--output",
        str(path),
    ]

    if proxy:
        command += ["--proxy", proxy]

    command.append(url)
    return command


def ensure_models(root: pathlib.Path) -> int:
    """Fetch the GGUF models missing from the gitignored assets/models directory."""
    directory = root / "assets" / "models"
    missing = [name for name in MODEL_NAMES if not (directory / name).is_file()]

    if not missing:
        print(f"models: {len(MODEL_NAMES)} files already present in {directory}")
        return 0

    directory.mkdir(parents=True, exist_ok=True)
    proxy = build.environment.proxy_url()

    for name in missing:
        path = directory / name
        command = _download_command(MODEL_URL.format(name), path, proxy)
        code = common.process.run(command, root)

        if code != 0:
            sys.stderr.write(
                f"error: failed to download {name} from HuggingFace (exit {code}).\n"
            )

            return 1

        if not path.is_file():
            sys.stderr.write(f"error: download of {name} produced no file at {path}.\n")
            return 1

    print(f"models: downloaded {len(missing)} file(s) into {directory}")
    return 0
