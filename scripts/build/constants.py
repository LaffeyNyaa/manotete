from __future__ import annotations

TRIPLET: str = "x64-windows-static-md"
LINUX_TRIPLET: str = "x64-linux-static"
ANDROID_TRIPLET: str = "arm64-android-mano"
ANDROID_PLATFORM: str = "android-28"
ANDROID_ABI: str = "arm64-v8a"
PACKAGE_NAME: str = "com.laffeynyaa.manotete"
KEYSTORE_ALIAS: str = "manotete"
DEFAULT_PROXY: str = "http://127.0.0.1:7897"


class Toolchain:
    """CMake settings for one compiler."""

    def __init__(
        self,
        name: str,
        multi_config: bool,
        generator: list[str],
        compilers: list[str],
    ) -> None:
        self.name = name
        self.multi_config = multi_config
        self.generator = generator
        self.compilers = compilers

    @property
    def generator_label(self) -> str:
        return self.generator[1] if self.generator else ""


TOOLCHAINS: dict[str, Toolchain] = {
    "clang": Toolchain(
        "clang",
        multi_config=False,
        generator=["-G", "Ninja"],
        compilers=[
            "-DCMAKE_C_COMPILER=clang",
            "-DCMAKE_CXX_COMPILER=clang++",
        ],
    ),
    "gcc": Toolchain(
        "gcc",
        multi_config=False,
        generator=["-G", "Ninja"],
        compilers=[
            "-DCMAKE_C_COMPILER=gcc",
            "-DCMAKE_CXX_COMPILER=g++",
        ],
    ),
    "msvc": Toolchain(
        "msvc",
        multi_config=True,
        generator=["-G", "Visual Studio 18 2026", "-A", "x64"],
        compilers=[],
    ),
}
