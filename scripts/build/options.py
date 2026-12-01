from __future__ import annotations
from argparse import ArgumentParser
from sys import exit, stderr

from build.constants import TOOLCHAINS, Toolchain


class Options:
    def __init__(
        self,
        toolchain: Toolchain | None,
        configuration: str,
        android: bool,
        inference: bool,
    ) -> None:
        self.toolchain = toolchain
        self.configuration = configuration
        self.android = android
        self.inference = inference


def parse_args(argv: list[str]) -> Options:
    """Return the selected toolchain, configuration and build switches."""
    parser = ArgumentParser(
        description="Configure and build the project.",
        epilog="Defaults to clang + debug when no options are given.",
    )

    compiler_group = parser.add_mutually_exclusive_group()

    compiler_group.add_argument(
        "--msvc",
        action="store_const",
        const="msvc",
        dest="compiler",
        help="use the MSVC toolchain",
    )

    compiler_group.add_argument(
        "--clang",
        action="store_const",
        const="clang",
        dest="compiler",
        help="use the Clang toolchain",
    )

    compiler_group.add_argument(
        "--gcc",
        action="store_const",
        const="gcc",
        dest="compiler",
        help="use the GCC toolchain",
    )

    config_group = parser.add_mutually_exclusive_group()

    config_group.add_argument(
        "--debug",
        action="store_const",
        const="Debug",
        dest="configuration",
        help="build the Debug configuration",
    )

    config_group.add_argument(
        "--release",
        action="store_const",
        const="Release",
        dest="configuration",
        help="build the Release configuration",
    )

    parser.add_argument(
        "--android",
        action="store_true",
        help="build the Android APK instead of the native host build",
    )

    parser.add_argument(
        "--inference",
        action="store_true",
        help="build the inference DLL and sync models to dist",
    )

    parser.set_defaults(
        compiler="clang",
        configuration="Debug",
        android=False,
        inference=False,
    )

    args = parser.parse_args(argv)

    if args.android and args.compiler != "clang":
        stderr.write("error: --android ignores compiler options.\n")
        exit(1)

    if args.android and args.inference:
        stderr.write("error: --android does not support --inference.\n")
        exit(1)

    toolchain = None if args.android else TOOLCHAINS[args.compiler]
    return Options(toolchain, args.configuration, args.android, args.inference)
