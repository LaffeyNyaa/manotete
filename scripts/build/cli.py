import shutil
import sys

import build.android
import build.models
import build.native
import build.options
import common.paths


def main() -> int:
    options = build.options.parse_args(sys.argv[1:])

    root = common.paths.repository_root()
    common.paths.require_repository_root(root)

    if shutil.which("cmake") is None:
        sys.stderr.write("error: cmake not found in PATH.\n")
        sys.stderr.write("       Install CMake and add it to PATH.\n")
        return 1

    if options.inference and not options.android:
        rc = build.models.ensure_models(root)

        if rc != 0:
            return rc

    if options.android:
        return build.android.android_flow(root, options.configuration)

    return build.native.native_flow(
        root,
        options.toolchain,
        options.configuration,
        options.inference,
        options.run_tests,
    )
