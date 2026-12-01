from __future__ import annotations
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from sys import stderr
from time import perf_counter

from format.commands import require_tools, resolve_prettier
from format.common import _format_duration, repository_root, require_repository_root

from format.concurrent import (
    _cpu_workers,
    _io_workers,
    _run_stages_parallel,
    _snapshot_parallel,
    run_final_pass_parallel,
)

from format.report import _candidates, _classify, report
from format.targets import _skip_without_config, collect_targets


def main() -> int:
    start = perf_counter()
    root = repository_root()
    require_repository_root(root)

    targets = collect_targets(root)
    _skip_without_config(root, targets)

    if not require_tools(targets):
        return 1

    prettier_executable = resolve_prettier()

    candidates = _candidates(targets)

    # Pools are created only after all early-return branches, strictly inside
    # main() (never at import time) so a Windows spawn re-import never recurses.
    with (
        ThreadPoolExecutor(max_workers=_io_workers()) as io_pool,
        ProcessPoolExecutor(max_workers=_cpu_workers()) as cpu_pool,
    ):
        before = _snapshot_parallel(candidates, io_pool)

        outcomes, post_jobs = _run_stages_parallel(
            root, targets, prettier_executable, io_pool
        )

        # The final pass runs only after every formatter is done, and fuses each
        # file's blank-line pass, final-newline fix and classification snapshot
        # into a single read/write cycle.
        final_outcomes, before_newline, final = run_final_pass_parallel(
            targets.text, post_jobs, cpu_pool
        )

        outcomes += final_outcomes

        # Emit every deferred message in the exact serial order, once, before
        # the report. The failed list is assembled from the same sorted key and
        # deliberately keeps duplicates.
        ordered = sorted(outcomes, key=lambda outcome: outcome.key)

        for outcome in ordered:
            if outcome.message:
                stderr.write(outcome.message)

        stderr.flush()

        failed = [outcome.path for outcome in ordered if outcome.failed]

        listed, unchanged, newline = _classify(
            candidates, before, before_newline, final, failed
        )

        report(listed, unchanged, failed, newline, targets.skipped, root)

        print(f"elapsed: {_format_duration(perf_counter() - start)}")

    # Normalize the exit code to 0 (all good) or 1 (anything to report).
    return 1 if failed else 0
