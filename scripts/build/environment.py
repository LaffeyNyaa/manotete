import os
import pathlib
import shutil
import sys

import build.constants
import common.process


def vcpkg_toolchain_file() -> pathlib.Path:
    """Resolve the vcpkg toolchain file from ``VCPKG_ROOT``."""
    root = os.environ.get("VCPKG_ROOT", "")

    if not root:
        sys.stderr.write(
            "error: VCPKG_ROOT environment variable is not set or empty.\n"
            "       Set it to your vcpkg installation directory.\n"
        )

        sys.exit(1)

    return pathlib.Path(root) / "scripts" / "buildsystems" / "vcpkg.cmake"


def triplet_arguments(root: pathlib.Path) -> list[str]:
    """Return the vcpkg triplet arguments for the host platform."""
    if os.name == "nt":
        return [f"-DVCPKG_TARGET_TRIPLET={build.constants.TRIPLET}"]

    return [
        f"-DVCPKG_TARGET_TRIPLET={build.constants.LINUX_TRIPLET}",
        f"-DVCPKG_OVERLAY_TRIPLETS={root / 'cmake' / 'triplets'}",
    ]


def overlay_ports_directory(root: pathlib.Path) -> pathlib.Path:
    """Return the project's vcpkg overlay ports directory."""
    return root / "cmake" / "overlay-ports"


def android_sdk_directory() -> pathlib.Path:
    """Locate the Android SDK."""
    for name in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        value = os.environ.get(name, "")

        if value and pathlib.Path(value).is_dir():
            return pathlib.Path(value)

    local_app_data = os.environ.get("LOCALAPPDATA", "")

    if local_app_data:
        fallback = pathlib.Path(local_app_data) / "Android" / "Sdk"

        if fallback.is_dir():
            return fallback

    sys.stderr.write("error: Android SDK not found; set ANDROID_HOME.\n")
    sys.exit(1)


def android_ndk_directory(sdk: pathlib.Path) -> pathlib.Path:
    """Pick the newest installed NDK, honoring an existing ANDROID_NDK_HOME."""
    for name in ("ANDROID_NDK_HOME", "ANDROID_NDK_ROOT", "NDK_ROOT"):
        value = os.environ.get(name, "")

        if (
            value
            and (
                pathlib.Path(value) / "build" / "cmake" / "android.toolchain.cmake"
            ).is_file()
        ):
            return pathlib.Path(value)

    ndk_root = sdk / "ndk"

    if not ndk_root.is_dir():
        sys.stderr.write(
            f"error: no NDK directory found under the Android SDK at {ndk_root}.\n"
            "       Install one with sdkmanager (e.g. 'ndk;27.3.13750724').\n"
        )

        sys.exit(1)

    ndks = sorted(
        (p for p in ndk_root.iterdir() if p.is_dir()),
        key=lambda p: [int(x) for x in p.name.split(".") if x.isdigit()],
    )

    if not ndks:
        sys.stderr.write("error: no NDK found under the Android SDK.\n")
        sys.exit(1)

    return ndks[-1]


def java_home() -> str:
    """Resolve JAVA_HOME from the java executable on PATH."""
    existing = os.environ.get("JAVA_HOME", "")

    if existing:
        return existing

    java = shutil.which("java")

    if java is None:
        sys.stderr.write("error: java not found in PATH; a JDK 17+ is required.\n")
        sys.exit(1)

    return str(pathlib.Path(java).resolve().parent.parent)


def verify_keystore_alias(java: str) -> None:
    """Fail early when the keystore lacks the game's signing alias."""
    store = os.environ.get("ANDROID_KEYSTORE_PATH", "")
    password = os.environ.get("ANDROID_KEYSTORE_PASSWORD", "")

    if not store or not password:
        sys.stderr.write(
            "error: ANDROID_KEYSTORE_PATH / ANDROID_KEYSTORE_PASSWORD must be set\n"
            "       to sign the APK.\n"
        )

        sys.exit(1)

    if not pathlib.Path(store).is_file():
        sys.stderr.write(f"error: keystore file not found: {store}\n")
        sys.exit(1)

    keytool = str(
        pathlib.Path(java) / "bin" / ("keytool.exe" if os.name == "nt" else "keytool")
    )

    if not pathlib.Path(keytool).is_file():
        keytool = "keytool"

    code, output = common.process.capture(
        # The password travels as an environment reference, not an argv slot
        # every local process listing can read.
        [
            keytool,
            "-list",
            "-keystore",
            store,
            "-storepass:env",
            "ANDROID_KEYSTORE_PASSWORD",
        ],
        pathlib.Path.cwd(),
    )

    if code != 0 or build.constants.KEYSTORE_ALIAS not in output:
        sys.stderr.write(
            f"error: keystore {store} has no '{build.constants.KEYSTORE_ALIAS}' alias.\n"
            "       Add it with keytool -genkeypair before building the APK.\n"
        )

        sys.exit(1)
