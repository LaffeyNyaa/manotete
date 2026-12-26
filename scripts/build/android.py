import os
import pathlib
import re
import shutil
import sys
import time

import build.constants
import build.environment
import common.process


def android_configure(
    root: pathlib.Path, configuration: str, ndk: pathlib.Path
) -> tuple[list[str], dict[str, str]]:
    """Return the CMake configure command and environment for Android."""
    build_directory = f"build/android-{configuration.lower()}"

    command = [
        "cmake",
        "-S",
        ".",
        "-B",
        build_directory,
        "-G",
        "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={build.environment.vcpkg_toolchain_file()}",
        f"-DVCPKG_CHAINLOAD_TOOLCHAIN_FILE={ndk / 'build' / 'cmake' / 'android.toolchain.cmake'}",
        f"-DVCPKG_TARGET_TRIPLET={build.constants.ANDROID_TRIPLET}",
        f"-DVCPKG_OVERLAY_TRIPLETS={root / 'cmake' / 'triplets'}",
        f"-DVCPKG_OVERLAY_PORTS={build.environment.overlay_ports_directory(root)}",
        f"-DCMAKE_BUILD_TYPE={configuration}",
        f"-DANDROID_PLATFORM={build.constants.ANDROID_PLATFORM}",
        f"-DANDROID_ABI={build.constants.ANDROID_ABI}",
        # 16 KB page sizes are a Google Play requirement for apps targeting
        # API 35+, and the NDK's linker still defaults to 4 KB.
        "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384",
        "-DCMAKE_MODULE_LINKER_FLAGS=-Wl,-z,max-page-size=16384",
        # The NDK's own toolchain files still declare a pre-3.10 minimum, so
        # every modern CMake flags them as deprecated; the files are outside
        # this repository's control, which is the only source of that noise.
        # The -W switch replaces the deprecated CMAKE_WARN_DEPRECATED variable.
        "-Wno-deprecated",
    ]

    environment = os.environ.copy()
    environment["ANDROID_NDK_HOME"] = str(ndk)
    environment["ANDROID_PLATFORM"] = build.constants.ANDROID_PLATFORM
    environment["ANDROID_ABI"] = build.constants.ANDROID_ABI
    return command, environment


def copy_tree(source: pathlib.Path, target: pathlib.Path) -> None:
    """Copy a directory tree, creating parents as needed."""
    shutil.copytree(source, target, dirs_exist_ok=True)


def properties_value(path: pathlib.Path) -> str:
    """Escape a filesystem path for a Java properties value.

    The properties format treats backslash, colon and equals as syntax and a
    line break as the end of the entry, so a checkout directory containing one
    would silently corrupt the file; a newline cannot be escaped at all.
    """
    text = str(path)

    if "\n" in text or "\r" in text:
        raise SystemExit(f"error: path cannot contain a line break: {text!r}")

    return (
        text.replace("\\", "\\\\")
        .replace(":", "\\:")
        .replace("=", "\\=")
        .replace(" ", "\\ ")
    )


def write_gradle_properties(apk: pathlib.Path, root: pathlib.Path) -> None:
    """Add the checkout-specific SDL java path to the staged gradle.properties."""
    # The committed apps/android/gradle.properties owns the shared settings and
    # staging already copied it; rewriting the whole file would shadow any edit
    # to it, so only the path that varies per machine is upserted.
    properties = apk / "gradle.properties"

    entry = (
        "manoteteSdlJavaDir="
        f"{properties_value(root / 'third_party' / 'sdl3' / 'android' / 'java')}"
    )

    if properties.is_file():
        lines = properties.read_text(encoding="utf-8").splitlines()
    else:
        lines = []

    lines = [line for line in lines if not line.startswith("manoteteSdlJavaDir=")]
    lines.append(entry)
    properties.write_text("\n".join(lines) + "\n", encoding="utf-8")


def write_local_properties(apk: pathlib.Path, sdk: pathlib.Path) -> None:
    """Point Gradle at the Android SDK."""
    (apk / "local.properties").write_text(
        f"sdk.dir={properties_value(sdk)}\n", encoding="utf-8"
    )


def gradle_build_type(configuration: str) -> str:
    """Return the Gradle build type that packages a CMake configuration."""
    return "Debug" if configuration == "Debug" else "Release"


def stage_jni_libs(
    apk: pathlib.Path,
    build_directory: pathlib.Path,
    configuration: str,
    ndk: pathlib.Path,
) -> int:
    """Collect the shared libraries the APK must ship."""
    installed = build_directory / "vcpkg_installed" / build.constants.ANDROID_TRIPLET
    build_type = gradle_build_type(configuration)

    libraries = (
        installed / "debug" / "lib" if build_type == "Debug" else installed / "lib"
    )

    if not libraries.is_dir():
        sys.stderr.write(f"error: vcpkg library directory {libraries} is missing.\n")

        return 1

    main_library = build_directory / "obj" / "libmain.so"

    if not main_library.is_file():
        sys.stderr.write(
            f"error: {build_directory}/obj/libmain.so was not produced by the build.\n"
        )

        return 1

    destination = apk / "app" / "libs" / build.constants.ANDROID_ABI
    destination.mkdir(parents=True, exist_ok=True)

    host = "windows-x86_64" if os.name == "nt" else "linux-x86_64"
    suffix = ".exe" if os.name == "nt" else ""
    tools = ndk / "toolchains" / "llvm" / "prebuilt" / host / "bin"
    readelf = tools / f"llvm-readelf{suffix}"

    wanted = runtime_closure(main_library, [libraries], readelf)
    wanted.discard(main_library.name)

    shutil.copy2(main_library, destination / main_library.name)

    copied = 1

    for name in sorted(wanted):
        shutil.copy2(libraries / name, destination / name)
        copied += 1

    print(f"jniLibs: {copied} shared libraries under {destination}")

    if build_type == "Release":
        return strip_shared_libraries(destination, ndk)

    return 0


def needed_libraries(library: pathlib.Path, readelf: pathlib.Path) -> list[str]:
    """Return the dynamic dependencies declared by a shared library."""
    code, output = common.process.capture(
        [str(readelf), "-d", str(library)], library.parent
    )

    if code != 0:
        raise SystemExit(
            f"error: could not read the dynamic dependencies of {library.name}."
        )

    return re.findall(r"\(NEEDED\)\s+Shared library: \[([\w.-]+)\]", output)


ANDROID_SYSTEM_LIBRARIES = frozenset(
    {
        "libc.so",
        "libm.so",
        "libdl.so",
        "liblog.so",
        "libandroid.so",
        "libmediandk.so",
        "libEGL.so",
        "libGLESv1_CM.so",
        "libGLESv2.so",
        "libGLESv3.so",
        "libOpenSLES.so",
        "libvulkan.so",
        "libnativewindow.so",
    }
)


def runtime_closure(
    entry: pathlib.Path, directories: list[pathlib.Path], readelf: pathlib.Path
) -> set[str]:
    """Return the shared library names needed by the entry and its closure."""
    available = {
        path.name for directory in directories for path in directory.glob("*.so")
    }

    wanted = {entry.name}
    queue = [entry]

    while queue:
        for name in needed_libraries(queue.pop(), readelf):
            if name in wanted:
                continue

            if name in available:
                wanted.add(name)

                queue.append(
                    next(d / name for d in directories if (d / name).is_file())
                )
            elif name not in ANDROID_SYSTEM_LIBRARIES:
                raise SystemExit(
                    f"error: {name} is needed at runtime but is not in the "
                    "vcpkg install or the Android system libraries."
                )

    return wanted


def strip_shared_libraries(destination: pathlib.Path, ndk: pathlib.Path) -> int:
    """Strip staged shared libraries with the NDK llvm-strip tool."""
    host = "windows-x86_64" if os.name == "nt" else "linux-x86_64"
    binary = "llvm-strip.exe" if os.name == "nt" else "llvm-strip"
    tool = ndk / "toolchains" / "llvm" / "prebuilt" / host / "bin" / binary

    if not tool.is_file():
        sys.stderr.write(f"error: llvm-strip not found at {tool}\n")
        return 1

    libraries = sorted(destination.glob("*.so"))

    for library in libraries:
        if common.process.run([str(tool), str(library)], destination) != 0:
            return 1

    size = sum(library.stat().st_size for library in libraries) / 1048576
    print(f"strip: {len(libraries)} shared libraries ({size:.1f} MB)")
    return 0


def stage_assets(apk: pathlib.Path, root: pathlib.Path) -> None:
    """Copy game assets (excluding models) into the APK and write the list."""
    source = root / "assets"
    destination = apk / "app" / "src" / "main" / "assets"
    destination.mkdir(parents=True, exist_ok=True)

    entries: list[str] = []

    for path in sorted(source.rglob("*")):
        relative = path.relative_to(source)

        if relative.parts[0] == "models":
            continue

        if path.is_dir():
            (destination / relative).mkdir(parents=True, exist_ok=True)
            continue

        shutil.copy2(path, destination / relative)
        entries.append(relative.as_posix())

    # The APK packs no separate license files: every text is compiled into the
    # binary and shown by the About screen, and the source distributed with
    # the APK covers the license terms and the written offer, so a second copy
    # inside the package would only add weight.

    (destination / "assets.list").write_text(
        "\n".join(entries) + "\n", encoding="utf-8"
    )

    print(f"assets: {len(entries)} files staged")


def stage_apk_project(
    root: pathlib.Path,
    build_directory: pathlib.Path,
    sdk: pathlib.Path,
    ndk: pathlib.Path,
    configuration: str,
) -> tuple[pathlib.Path, int]:
    """Assemble the Gradle project from the template and build outputs."""
    apk = build_directory / "apk"

    if apk.exists():
        shutil.rmtree(apk)

    apk.mkdir(parents=True)
    copy_tree(root / "apps" / "android", apk)
    write_gradle_properties(apk, root)
    write_local_properties(apk, sdk)

    if stage_jni_libs(apk, build_directory, configuration, ndk) != 0:
        return apk, 1

    stage_assets(apk, root)
    return apk, 0


def build_apk(
    apk: pathlib.Path, configuration: str, java: str
) -> tuple[pathlib.Path, int]:
    """Run the Gradle build and return the produced APK path."""
    build_type = gradle_build_type(configuration)
    task = f"assemble{build_type}"
    environment = os.environ.copy()
    environment["JAVA_HOME"] = java
    gradle = apk / ("gradlew.bat" if os.name == "nt" else "gradlew")

    if os.name != "nt":
        gradle.chmod(gradle.stat().st_mode | 0o111)

    code = common.process.run([str(gradle), task, "--no-daemon"], apk, env=environment)

    if code != 0:
        return pathlib.Path(), code

    output = apk / "app" / "build" / "outputs" / "apk" / build_type.lower()
    apks = list(output.glob("*.apk"))

    if not apks:
        sys.stderr.write(f"error: no APK found under {output}\n")
        return pathlib.Path(), 1

    return apks[0], 0


def android_flow(root: pathlib.Path, configuration: str) -> int:
    """Configure, build and package the Android APK."""
    sdk = build.environment.android_sdk_directory()
    ndk = build.environment.android_ndk_directory(sdk)
    java = build.environment.java_home()
    build.environment.verify_keystore_alias(java)
    print(f"android: sdk={sdk}")
    print(f"android: ndk={ndk}")
    print(f"android: java={java}")

    build_directory = root / f"build/android-{configuration.lower()}"
    configure_cmd, configure_env = android_configure(root, configuration, ndk)
    label = f"android / {configuration} / {build.constants.ANDROID_TRIPLET}"

    start = time.perf_counter()
    print(f"[1/4] configure  {label}")
    rc = common.process.run(configure_cmd, root, env=configure_env)

    if rc != 0:
        print(f"\n!!! configure failed for {label} (exit {rc})")
        return rc

    print(f"[2/4] build      {label}")

    rc = common.process.run(
        ["cmake", "--build", str(build_directory), "--target", "main", "--parallel"],
        root,
        env=configure_env,
    )

    if rc != 0:
        print(f"\n!!! build failed for {label} (exit {rc})")
        return rc

    print(f"[3/4] stage      {label}")
    apk, rc = stage_apk_project(root, build_directory, sdk, ndk, configuration)

    if rc != 0:
        print("\n!!! staging failed")
        return rc

    print(f"[4/4] gradle     {label}")
    produced, rc = build_apk(apk, configuration, java)

    if rc != 0:
        print(f"\n!!! gradle build failed (exit {rc})")
        return rc

    final = build_directory / "dist" / f"manotete-{configuration.lower()}.apk"
    final.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(produced, final)

    elapsed = time.perf_counter() - start
    print(f"\nsuccess: built {label} in {common.process.format_duration(elapsed)}")
    print(f"apk: {final} ({build.constants.PACKAGE_NAME})")
    return 0
