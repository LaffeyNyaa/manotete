import concurrent.futures
import sys
import time

import check.cli
import common.paths
import common.process
import format.commands
import format.concurrent
import format.report
import format.targets


def main() -> int:
    start = time.perf_counter()
    root = common.paths.repository_root()
    common.paths.require_repository_root(root)

    targets = format.targets.collect_targets(root)
    format.targets._require_config(root, targets)

    if not format.commands.require_tools(targets):
        return 1

    prettier_executable = format.commands.resolve_prettier()

    candidates = format.report._candidates(targets)

    # Pools are created only after all early-return branches, strictly inside
    # main() (never at import time) so a Windows spawn re-import never recurses.
    with (
        concurrent.futures.ThreadPoolExecutor(
            max_workers=format.concurrent._io_workers()
        ) as io_pool,
        concurrent.futures.ProcessPoolExecutor(
            max_workers=format.concurrent._cpu_workers()
        ) as cpu_pool,
    ):
        before = dict(targets.text_data)

        outcomes, post_jobs = format.concurrent._run_stages_parallel(
            root, targets, prettier_executable, io_pool
        )

        # The final pass runs only after every formatter is done, and fuses each
        # file's blank-line pass, final-newline fix and classification snapshot
        # into a single read/write cycle.
        final_outcomes, before_newline, final = (
            format.concurrent.run_final_pass_parallel(targets.text, post_jobs, cpu_pool)
        )

        outcomes += final_outcomes

        # Emit every deferred message in the exact serial order, once, before
        # the report. The failed list is assembled from the same sorted key and
        # deliberately keeps duplicates.
        ordered = sorted(outcomes, key=lambda outcome: outcome.key)

        for outcome in ordered:
            if outcome.message:
                sys.stderr.write(outcome.message)

        sys.stderr.flush()

        failed = [outcome.path for outcome in ordered if outcome.failed]

        listed, unchanged, newline = format.report._classify(
            candidates, before, before_newline, final, failed
        )

        format.report.report(listed, unchanged, failed, newline, targets.skipped, root)

        print(f"elapsed: {common.process.format_duration(time.perf_counter() - start)}")

    check_code = check.cli.check_repository(root)

    # Normalize the exit code to 0 (all good) or 1 (anything to report).
    return 1 if failed or check_code else 0
