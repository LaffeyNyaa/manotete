from __future__ import annotations
from pathlib import Path
from time import perf_counter

from build.constants import Toolchain

from build.environment import (
    overlay_ports_directory,
    triplet_arguments,
    vcpkg_toolchain_file,
)

from build.process import _format_duration, run


def native_flow(
    root: Path, toolchain: Toolchain, configuration: str, inference: bool
) -> int:
    """Configure and build the native host target."""
    build_directory = f"build/{toolchain.name}-{configuration.lower()}"
    triplet = triplet_arguments(root)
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
        f"-DCMAKE_TOOLCHAIN_FILE={vcpkg_toolchain_file()}",
        *triplet,
        f"-DVCPKG_OVERLAY_PORTS={overlay_ports_directory(root)}",
        f"-DMANO_BUILD_INFERENCE={'ON' if inference else 'OFF'}",
    ]

    build_cmd = ["cmake", "--build", build_directory, "--parallel"]

    if toolchain.multi_config:
        build_cmd += ["--config", configuration]
    else:
        configure_cmd.append(f"-DCMAKE_BUILD_TYPE={configuration}")

    configure_cmd += toolchain.compilers

    start = perf_counter()
    print(f"[1/3] configure  {label}")
    rc = run(configure_cmd, root)

    if rc != 0:
        print(f"\n!!! configure failed for {label} (exit {rc})")
        return rc

    print(f"[2/3] build      {label}")
    rc = run(build_cmd, root)

    if rc != 0:
        print(f"\n!!! build failed for {label} (exit {rc})")
        return rc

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

    rc = run(test_cmd, root)

    if rc != 0:
        print(f"\n!!! tests failed for {label} (exit {rc})")
        return rc

    elapsed = perf_counter() - start
    print(f"\nsuccess: built {label} in '{build_directory}'")
    print(f"dist: {build_directory}/dist")
    print(f"elapsed: {_format_duration(elapsed)}")
    return 0
