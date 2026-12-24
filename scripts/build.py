#!/usr/bin/env python3
"""Configure, build and test the project for a chosen compiler and configuration.

The native flow runs the Catch2 suite with CTest after a successful build.

Usage:
    python scripts/build.py [--msvc | --clang | --gcc] [--debug | --release | --minsizerel] [--inference] [--no-tests]
    python scripts/build.py --android [--debug | --release | --minsizerel]

With no arguments the default is clang + debug. The default native build
excludes the inference module and models. ``--inference`` builds the
inference DLL and downloads missing models from HuggingFace into
``assets/models``, then syncs them to ``dist/models`` after the build.
``--no-tests`` disables the Catch2 suite when a caller such as the Docker
image only needs the executable. ``--android`` cannot be combined with
``--inference``. Must be run from the repository root; ``VCPKG_ROOT`` must be
set. On Windows, launch from a
Developer Command Prompt with the selected toolchain and ``ninja`` on PATH
(clang/gcc use the Ninja generator, MSVC uses the Visual Studio generator).

``--android`` builds the arm64-v8a APK instead of the native host build. It
requires ``ANDROID_HOME`` (or the SDK under ``%LOCALAPPDATA%/Android/Sdk``),
the signing variables ``ANDROID_KEYSTORE_PATH`` / ``ANDROID_KEYSTORE_PASSWORD``
with a ``manotete`` alias, and network access for the Gradle wrapper and
Maven dependencies.
"""

import build.cli

if __name__ == "__main__":
    exit(build.cli.main())
