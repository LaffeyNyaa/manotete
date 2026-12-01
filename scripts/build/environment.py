from __future__ import annotations
from os import environ, name as os_name
from pathlib import Path
from shutil import which
from sys import exit, stderr

from build.constants import DEFAULT_PROXY, KEYSTORE_ALIAS, LINUX_TRIPLET, TRIPLET
from build.process import capture


def repository_root() -> Path:
    """Return the current working directory, treated as the repository root."""
    return Path.cwd()


def require_repository_root(root: Path) -> None:
    """Exit with status 1 if the mandatory repo files are missing."""
    for required in ("CMakeLists.txt", "vcpkg.json"):
        if not (root / required).is_file():
            stderr.write(f"error: {required} not found in the current directory.\n")
            stderr.write("       Run this script from the repository root.\n")
            exit(1)


def vcpkg_toolchain_file() -> Path:
    """Resolve the vcpkg toolchain file from ``VCPKG_ROOT``."""
    root = environ.get("VCPKG_ROOT", "")

    if not root:
        stderr.write("error: VCPKG_ROOT environment variable is not set or empty.\n")

        stderr.write("       Set it to your vcpkg installation directory.\n")
        exit(1)

    return Path(root) / "scripts" / "buildsystems" / "vcpkg.cmake"


def triplet_arguments(root: Path) -> list[str]:
    """Return the vcpkg triplet arguments for the host platform."""
    if os_name == "nt":
        return [f"-DVCPKG_TARGET_TRIPLET={TRIPLET}"]

    return [
        f"-DVCPKG_TARGET_TRIPLET={LINUX_TRIPLET}",
        f"-DVCPKG_OVERLAY_TRIPLETS={root / 'cmake' / 'triplets'}",
    ]


def overlay_ports_directory(root: Path) -> Path:
    """Return the project's vcpkg overlay ports directory."""
    return root / "cmake" / "overlay-ports"


def _normalize_proxy(value: str) -> str:
    """Add an http scheme to a registry proxy address that has none."""
    value = value.strip()

    if not value:
        return ""

    if "://" in value:
        return value

    return f"http://{value}"


def _windows_proxy() -> str:
    """Read the current user's Internet Settings proxy from the Windows registry."""
    import winreg

    path = r"Software\Microsoft\Windows\CurrentVersion\Internet Settings"

    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, path) as key:
            enabled, _ = winreg.QueryValueEx(key, "ProxyEnable")
            server, _ = winreg.QueryValueEx(key, "ProxyServer")
    except OSError:
        return ""

    if enabled != 1 or not server:
        return ""

    entries = dict(part.split("=", 1) for part in server.split(";") if "=" in part)
    address = entries.get("https", entries.get("http", server))

    return _normalize_proxy(address)


def proxy_url() -> str:
    """Return the proxy to use for downloads (Gradle wrapper, Maven, models).

    The loopback default is a Windows development convenience; Linux builds,
    CI and Docker must stay direct unless a proxy is configured in the
    environment.
    """

    for name in (
        "HTTPS_PROXY",
        "https_proxy",
        "HTTP_PROXY",
        "http_proxy",
        "ALL_PROXY",
        "all_proxy",
    ):
        value = environ.get(name, "")

        if value:
            return value

    if os_name == "nt":
        detected = _windows_proxy()

        if detected:
            return detected

        return DEFAULT_PROXY

    return ""


def android_sdk_directory() -> Path:
    """Locate the Android SDK."""
    for name in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        value = environ.get(name, "")

        if value and Path(value).is_dir():
            return Path(value)

    fallback = Path(environ.get("LOCALAPPDATA", "")) / "Android" / "Sdk"

    if fallback.is_dir():
        return fallback

    stderr.write("error: Android SDK not found; set ANDROID_HOME.\n")
    exit(1)


def android_ndk_directory(sdk: Path) -> Path:
    """Pick the newest installed NDK, honoring an existing ANDROID_NDK_HOME."""
    for name in ("ANDROID_NDK_HOME", "ANDROID_NDK_ROOT", "NDK_ROOT"):
        value = environ.get(name, "")

        if (
            value
            and (Path(value) / "build" / "cmake" / "android.toolchain.cmake").is_file()
        ):
            return Path(value)

    ndks = sorted(
        (p for p in (sdk / "ndk").iterdir() if p.is_dir()),
        key=lambda p: [int(x) for x in p.name.split(".") if x.isdigit()],
    )

    if not ndks:
        stderr.write("error: no NDK found under the Android SDK.\n")
        exit(1)

    return ndks[-1]


def java_home() -> str:
    """Resolve JAVA_HOME from the java executable on PATH."""
    existing = environ.get("JAVA_HOME", "")

    if existing:
        return existing

    java = which("java")

    if java is None:
        stderr.write("error: java not found in PATH; a JDK 17+ is required.\n")
        exit(1)

    return str(Path(java).resolve().parent.parent)


def verify_keystore_alias(java: str) -> None:
    """Fail early when the keystore lacks the game's signing alias."""
    store = environ.get("ANDROID_KEYSTORE_PATH", "")
    password = environ.get("ANDROID_KEYSTORE_PASSWORD", "")

    if not store or not password:
        stderr.write(
            "error: ANDROID_KEYSTORE_PATH / ANDROID_KEYSTORE_PASSWORD must be set\n"
            "       to sign the APK.\n"
        )

        exit(1)

    if not Path(store).is_file():
        stderr.write(f"error: keystore file not found: {store}\n")
        exit(1)

    keytool = str(
        Path(java) / "bin" / ("keytool.exe" if os_name == "nt" else "keytool")
    )

    if not Path(keytool).is_file():
        keytool = "keytool"

    code, output = capture(
        [keytool, "-list", "-keystore", store, "-storepass", password],
        Path.cwd(),
    )

    if code != 0 or KEYSTORE_ALIAS not in output:
        stderr.write(
            f"error: keystore {store} has no '{KEYSTORE_ALIAS}' alias.\n"
            "       Add it with keytool -genkeypair before building the APK.\n"
        )

        exit(1)
