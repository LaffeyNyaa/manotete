import pathlib
import time

import build.constants
import build.environment
import common.process


def native_flow(
    root: pathlib.Path,
    toolchain: build.constants.Toolchain,
    configuration: str,
    inference: bool,
    run_tests: bool,
) -> int:
    """Configure and build the native host target."""
    build_directory = f"build/{toolchain.name}-{configuration.lower()}"
    triplet = build.environment.triplet_arguments(root)
    triplet_display = f" / {triplet[0].split('=', 1)[1]}" if triplet else ""
    inference_label = "+ inference" if inference else "- inference"
    label = f"{toolchain.name} / {configuration} / {toolchain.generator_label}{triplet_display} / {inference_label}"

    configure_cmd = [
        "cmake",
        "-S",
        ".",
        "-B",
        build_directory,
        *toolchain.generator,
        *triplet,
        f"-DVCPKG_OVERLAY_PORTS={build.environment.overlay_ports_directory(root)}",
        f"-DMANOTETE_BUILD_INFERENCE={'ON' if inference else 'OFF'}",
        f"-DMANOTETE_BUILD_TESTS={'ON' if run_tests else 'OFF'}",
    ]

    # A configured build directory already records the vcpkg toolchain file, and
    # passing it again only makes CMake report the variable as unused.
    cache_file = root / build_directory / "CMakeCache.txt"

    if not cache_file.exists():
        configure_cmd.append(
            f"-DCMAKE_TOOLCHAIN_FILE={build.environment.vcpkg_toolchain_file()}"
        )

    build_cmd = ["cmake", "--build", build_directory, "--parallel"]

    if toolchain.multi_config:
        build_cmd += ["--config", configuration]
    else:
        configure_cmd.append(f"-DCMAKE_BUILD_TYPE={configuration}")

    configure_cmd += toolchain.compilers

    start = time.perf_counter()
    print(f"[1/3] configure  {label}")
    rc = common.process.run(configure_cmd, root)

    if rc != 0:
        print(f"\n!!! configure failed for {label} (exit {rc})")
        return rc

    print(f"[2/3] build      {label}")
    rc = common.process.run(build_cmd, root)

    if rc != 0:
        print(f"\n!!! build failed for {label} (exit {rc})")
        return rc

    if run_tests:
        print(f"[3/3] test       {label}")

        test_cmd = [
            "ctest",
            "--test-dir",
            build_directory,
            "--output-on-failure",
            "--no-tests=ignore",
        ]

        if toolchain.multi_config:
            test_cmd += ["-C", configuration]

        rc = common.process.run(test_cmd, root)

        if rc != 0:
            print(f"\n!!! tests failed for {label} (exit {rc})")
            return rc

    elapsed = time.perf_counter() - start
    print(f"\nsuccess: built {label} in '{build_directory}'")
    print(f"dist: {build_directory}/dist")
    print(f"elapsed: {common.process.format_duration(elapsed)}")
    return 0
