import argparse
import concurrent.futures
import fnmatch
import os
import pathlib
import shutil
import sys
import time

import check_refactor_rules
import common.paths
import common.process
import lint.analysis
import lint.cache
import lint.constants
import lint.database
import lint.dependencies
import lint.model
import lint.report


def parse_args(argv: list[str]) -> argparse.Namespace:
    """Return the command-line view of this run."""
    parser = argparse.ArgumentParser(
        description="Run clang-tidy over the project's own sources.",
        epilog="Defaults to the newest build database that lists project sources.",
    )

    parser.add_argument(
        "build_dir",
        nargs="?",
        default=None,
        help="build directory holding compile_commands.json",
    )

    parser.add_argument(
        "--paths",
        nargs="+",
        default=[],
        metavar="GLOB",
        help="only analyze project sources matching these path prefixes or globs",
    )

    parser.add_argument(
        "--all",
        action="store_true",
        help="ignore the result cache and analyze every matched source",
    )

    parser.add_argument(
        "-j",
        "--jobs",
        type=int,
        default=0,
        metavar="N",
        help="parallel clang-tidy processes (default: all cores, capped)",
    )

    parser.add_argument(
        "--refactor-rules",
        action="store_true",
        help="also run check_refactor_rules.py in report mode and fail on its violations",
    )

    return parser.parse_args(argv)


def _select_units(
    root: pathlib.Path, candidates: list[pathlib.Path], patterns: list[str]
) -> tuple[pathlib.Path, list[tuple[pathlib.Path, dict]], int, set[str]]:
    """Return the first candidate whose database matches the requested sources,
    alongside every project path that database lists before filtering."""

    for build_dir in candidates:
        units, skipped = lint.database.collect_entries(root, build_dir)
        listed = {relative.as_posix() for relative, _entry in units}
        units = _apply_patterns(units, patterns)

        if units:
            return build_dir, units, skipped, listed

    names = ", ".join(build_dir.as_posix() for build_dir in candidates)

    sys.stderr.write(f"error: no project sources listed by {names}.\n")
    sys.stderr.write("       Re-run scripts/build.py, or pass its build directory.\n")
    raise SystemExit(1)


def _apply_patterns(
    units: list[tuple[pathlib.Path, dict]], patterns: list[str]
) -> list[tuple[pathlib.Path, dict]]:
    """Keep the units matching a pattern, and reject patterns matching none."""
    if not patterns:
        return units

    needles = [pattern.replace("\\", "/").strip("/") for pattern in patterns]
    matched = [False] * len(needles)
    kept: list[tuple[pathlib.Path, dict]] = []

    for relative, entry in units:
        posix = relative.as_posix()

        for index, needle in enumerate(needles):
            if posix == needle or posix.startswith(f"{needle}/"):
                matched[index] = True
                kept.append((relative, entry))
                break

            if fnmatch.fnmatch(posix, needle) or fnmatch.fnmatch(posix, f"{needle}/*"):
                matched[index] = True
                kept.append((relative, entry))
                break

    misses = [needle for needle, hit in zip(needles, matched) if not hit]

    if misses:
        sys.stderr.write(f"error: no project source matches {', '.join(misses)}.\n")
        raise SystemExit(1)

    return kept


def _collect_cached(
    stored: dict,
    units: list[tuple[pathlib.Path, dict]],
    deps: dict[pathlib.Path, list[str]],
    fingerprints: dict[pathlib.Path, tuple[str, str, str]],
) -> dict[pathlib.Path, dict]:
    """Return the units whose stored result still matches every input."""
    files = stored.get("files")

    if not isinstance(files, dict) or not deps:
        return {}

    hits: dict[pathlib.Path, dict] = {}

    for relative, _entry in units:
        entry = files.get(relative.as_posix())
        unit, command, dependencies = fingerprints[relative]

        if (
            isinstance(entry, dict)
            and entry.get("unit") == unit
            and entry.get("command") == command
            and entry.get("deps") == dependencies
            and dependencies != ""
        ):
            hits[relative] = entry

    return hits


def main() -> int:
    start = time.perf_counter()
    args = parse_args(sys.argv[1:])

    root = common.paths.repository_root()
    common.paths.require_repository_root(root)

    tidy = shutil.which(lint.constants.CLANG_TIDY)

    if tidy is None:
        sys.stderr.write(f"error: {lint.constants.CLANG_TIDY} not found in PATH.\n")
        sys.stderr.write("       Install it and add it to PATH.\n")
        return 1

    candidates = lint.database.database_candidates(root, args.build_dir)
    build_dir, units, skipped, listed = _select_units(root, candidates, args.paths)

    jobs = max(1, args.jobs or min(os.cpu_count() or 1, lint.constants.MAX_WORKERS))

    cache_path = (
        root
        / lint.constants.BUILD_DIR
        / lint.constants.CACHE_DIR
        / lint.constants.CACHE_FILE
    )

    config = root / ".clang-tidy"
    version = lint.cache.tool_version(tidy)
    config_digest = lint.cache.digest_file(config)
    stored = lint.cache.load(cache_path)
    deps = lint.dependencies.scan(root, units, jobs)
    seen: dict[str, str] = {}
    fingerprints: dict[pathlib.Path, tuple[str, str, str]] = {}

    for relative, entry in units:
        unit = lint.cache.digest_file(root / relative)

        command = lint.cache.digest_bytes(
            f"{entry.get('directory', '')}\n{entry.get('command', '')}".encode("utf-8")
        )

        dependencies = (
            lint.cache.digest_deps(deps[relative], seen) if relative in deps else ""
        )

        fingerprints[relative] = (unit, command, dependencies)

    usable = stored.get("tidy") == version and stored.get("config") == config_digest

    hits = (
        _collect_cached(stored, units, deps, fingerprints)
        if usable and not args.all
        else {}
    )

    stale = [pair for pair in units if pair[0] not in hits]
    results: dict[pathlib.Path, lint.model.UnitResult] = {}

    # Threads only supervise subprocesses, so the pool size is the clang-tidy
    # parallelism, capped below the core count to keep the machine usable.
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        for result in pool.map(
            lambda pair: lint.analysis.analyze(root, build_dir, pair[0]), stale
        ):
            results[result.source] = result

    files = dict(stored.get("files", {})) if usable else {}

    for relative, result in results.items():
        unit, command, dependencies = fingerprints[relative]

        files[relative.as_posix()] = {
            "unit": unit,
            "command": command,
            "deps": dependencies,
            "returncode": result.returncode,
            "failure": result.failure,
            "findings": [lint.cache.finding_to_json(f) for f in result.findings],
        }

    # Entries are reused by key alone, so pruning by file existence kept stale
    # rows forever once a source left the build database but stayed on disk,
    # and a fingerprint that drifted would squat until that exact key was
    # analyzed again. Keep only paths the selected database lists; a listed
    # file whose fingerprint moved was just re-analyzed and overwritten.
    files = {
        key: value
        for key, value in files.items()
        if key in listed and (root / pathlib.Path(key)).is_file()
    }

    lint.cache.save(cache_path, version, config_digest, files)

    findings = {finding for result in results.values() for finding in result.findings}

    failed = [
        (result.source, result.failure)
        for result in results.values()
        if result.returncode != 0
    ]

    for relative, entry in hits.items():
        if relative in results:
            continue

        findings.update(
            lint.cache.finding_from_json(raw) for raw in entry.get("findings", [])
        )

        if entry.get("returncode", 0) != 0:
            failed.append((relative, str(entry.get("failure", ""))))

    lint.report.report(sorted(findings), failed, len(units), len(hits), skipped)

    print(f"elapsed: {common.process.format_duration(time.perf_counter() - start)}")

    extra = (
        check_refactor_rules.main(["--fail-on", "all"]) if args.refactor_rules else 0
    )

    return 1 if findings or failed or extra else 0
