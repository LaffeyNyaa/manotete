from __future__ import annotations
from shutil import which
from sys import argv, stderr

from build.android import android_flow
from build.environment import repository_root, require_repository_root
from build.models import ensure_models
from build.native import native_flow
from build.options import parse_args


def main() -> int:
    options = parse_args(argv[1:])

    root = repository_root()
    require_repository_root(root)

    if which("cmake") is None:
        stderr.write("error: cmake not found in PATH.\n")
        stderr.write("       Install CMake and add it to PATH.\n")
        return 1

    if options.inference and not options.android:
        rc = ensure_models(root)

        if rc != 0:
            return rc

    if options.android:
        return android_flow(root, options.configuration)

    return native_flow(
        root, options.toolchain, options.configuration, options.inference
    )
