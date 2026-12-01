from __future__ import annotations
from collections.abc import Callable
from concurrent.futures import Executor
from functools import partial
from os import cpu_count
from pathlib import Path
from threading import Semaphore

from format.commands import (
    _run,
    check_json,
    clang_command,
    cmake_command,
    prettier_command,
    python_command,
)

from format.common import _fix_final_newline_data, _read_bytes

from format.constants import (
    _ADAPTIVE_THRESHOLD,
    _PRETTIER_LIMIT,
    BATCH_SIZE,
    BLACK,
    CLANG_FORMAT,
    CMAKE_FORMAT,
    PRETTIER,
)

from format.lexer import apply_blank_lines

from format.model import (
    _BatchCtx,
    _BlankPassStep,
    _FinalJob,
    _FinalResult,
    _Outcome,
    _OutcomeKey,
    _PPStep,
    _StagePlan,
    _Targets,
)

from format.rules import _RULES_BY_KEY


def _io_workers() -> int:
    """Return a bounded thread-pool size for I/O-bound work."""
    return max(1, min(cpu_count() or 1, 32))


def _cpu_workers() -> int:
    """Return a bounded process-pool size for lexical, GIL-bound work."""
    return max(1, min(cpu_count() or 1, 8))


def _format_postprocess_error(
    path: Path, kind: str | None, arg: str | None
) -> str | None:
    """Render a worker error into the exact byte-for-byte serial stderr text."""
    if kind == "os":
        return f"! {path}: {arg}\n"

    if kind == "unicode":
        return f"! {path}: not valid UTF-8 text.\n"

    return None


def _postprocess_outcome(
    key: _OutcomeKey, path: Path, error: tuple[str, str] | None
) -> _Outcome:
    """Build one stage's outcome from a worker error, or a silent success."""
    if error is None:
        return _Outcome(key, path, False, None)

    message = _format_postprocess_error(path, error[0], error[1])

    return _Outcome(key, path, message is not None, message)


def _final_worker(job: _FinalJob) -> _FinalResult:
    """Apply blank passes and the final-newline fix in one read/write cycle."""
    path = job.path
    before_outcome = None

    try:
        original = path.read_bytes()
    except OSError as error:
        failure = ("os", str(error))

        before_outcome = (
            _postprocess_outcome(job.before_key, path, failure)
            if job.before_key is not None
            else None
        )

        return _FinalResult(
            before_outcome,
            _postprocess_outcome(job.newline_key, path, failure),
            None,
            None,
        )

    data = original
    before_failure: tuple[str, str] | None = None

    for step in job.steps:
        try:
            text = data.decode("utf-8")
        except UnicodeError:
            before_failure = ("unicode", "")
            break

        formatted = apply_blank_lines(text, _RULES_BY_KEY[step.rules_key])

        if formatted != text:
            data = formatted.encode("utf-8")

    before_newline = data
    newline_failure: tuple[str, str] | None = None

    try:
        final = _fix_final_newline_data(data)
    except UnicodeError:
        final = data
        newline_failure = ("unicode", "")

    if final != original:
        try:
            path.write_bytes(final)
        except OSError as error:
            if newline_failure is None:
                newline_failure = ("os", str(error))

    if job.before_key is not None:
        before_outcome = _postprocess_outcome(job.before_key, path, before_failure)

    return _FinalResult(
        before_outcome,
        _postprocess_outcome(job.newline_key, path, newline_failure),
        before_newline,
        final,
    )


def run_final_pass_parallel(
    text_files: list[Path],
    post_jobs: list[tuple[Path, list[_PPStep], _OutcomeKey]],
    cpu_pool: Executor,
) -> tuple[list[_Outcome], dict[Path, bytes], dict[Path, bytes]]:
    """Fuse every file's blank passes and final-newline fix into one pass."""
    steps_by_path = {path: steps for path, steps, _key in post_jobs}
    key_by_path = {path: key for path, _steps, key in post_jobs}

    jobs = [
        _FinalJob(
            path=path,
            steps=steps_by_path.get(path, []),
            before_key=key_by_path.get(path),
            newline_key=(2, 0, 0, index, 0),
        )
        for index, path in enumerate(text_files)
    ]

    if len(jobs) < _ADAPTIVE_THRESHOLD:
        results = [_final_worker(job) for job in jobs]
    else:
        results = list(cpu_pool.map(_final_worker, jobs))

    outcomes: list[_Outcome] = []
    before_newline: dict[Path, bytes] = {}
    final: dict[Path, bytes] = {}

    for job, result in zip(jobs, results):
        if result.before_outcome is not None:
            outcomes.append(result.before_outcome)

        outcomes.append(result.newline_outcome)

        if result.before_newline is not None:
            before_newline[job.path] = result.before_newline

        if result.final is not None:
            final[job.path] = result.final

    return outcomes, before_newline, final


def _snapshot_parallel(files: list[Path], io_pool: Executor) -> dict[Path, bytes]:
    """Read every file's bytes in the I/O pool, preserving the read points."""
    paths = list(files)

    if not paths:
        return {}

    if len(paths) < _ADAPTIVE_THRESHOLD:
        datas = [_read_bytes(path) for path in paths]
    else:
        datas = list(io_pool.map(_read_bytes, paths))

    return {path: data for path, data in zip(paths, datas) if data is not None}


def _run_limited(
    command: list[str], root: Path, limit: Semaphore | None, capture: bool
) -> tuple[int, str]:
    """Run an external tool, optionally gated and with output suppressed."""
    if limit is None:
        return _run(command, root, capture)

    with limit:
        return _run(command, root, capture)


def _run_batch_task(
    job: tuple[list[str], Path, Semaphore | None, bool],
) -> tuple[int, str]:
    """Top-level worker that runs any one batched or re-run tool invocation."""
    command, root, limit, capture = job
    return _run_limited(command, root, limit, capture)


def _plan_formatter(
    tool: str,
    command_for: Callable[[list[Path]], list[str]],
    files: list[Path],
    root: Path,
    group_ord: int,
    steps_for: Callable[[Path], list[_PPStep]],
    validate: Callable[[Path], str] | None = None,
    batch_size: int = BATCH_SIZE,
    tool_limit: Semaphore | None = None,
) -> _StagePlan:
    """Preflight and slice one group into attribute-able batch jobs."""
    outcomes: list[_Outcome] = []
    index_of = {path: index for index, path in enumerate(files)}

    # Preflight stays serial so its (batch_idx=-1) messages keep file order.
    preflight_targets: list[Path] = []

    for index, path in enumerate(files):
        if validate is not None:
            message = validate(path)

            if message:
                outcomes.append(
                    _Outcome(
                        (1, group_ord, -1, index, 0),
                        path,
                        True,
                        f"! {tool} will not touch {path}:\n{message}\n",
                    )
                )

                continue

        preflight_targets.append(path)

    batches: list[_BatchCtx] = []

    chunks = [
        preflight_targets[i : i + batch_size]
        for i in range(0, len(preflight_targets), batch_size)
    ]

    for batch_index, chunk in enumerate(chunks):
        batches.append(
            _BatchCtx(
                tool=tool,
                group_ord=group_ord,
                batch_index=batch_index,
                paths=list(chunk),
                file_indices=[index_of[path] for path in chunk],
                steps=[steps_for(path) for path in chunk],
                command=command_for(chunk),
                command_for=command_for,
                limit=tool_limit,
            )
        )

    return _StagePlan(outcomes=outcomes, batches=batches, direct_post=[])


def _run_stages_parallel(
    root: Path,
    targets: _Targets,
    prettier_executable: str,
    io_pool: Executor,
) -> tuple[list[_Outcome], list[tuple[Path, list[_PPStep], _OutcomeKey]]]:
    """Plan every group, run all tools, and hand off the fused final jobs."""
    prettier_limit = Semaphore(_PRETTIER_LIMIT)
    plans: list[_StagePlan] = []

    if targets.clang:
        plans.append(
            _plan_formatter(
                CLANG_FORMAT,
                partial(clang_command, root),
                targets.clang,
                root,
                0,
                lambda _path: [_BlankPassStep("cpp")],
            )
        )

    if targets.shader:
        plans.append(
            _StagePlan(
                outcomes=[],
                batches=[],
                direct_post=[
                    (path, [_BlankPassStep("cpp")], (1, 1, 0, index, 0))
                    for index, path in enumerate(targets.shader)
                ],
            )
        )

    if targets.cmake:
        plans.append(
            _plan_formatter(
                CMAKE_FORMAT,
                partial(cmake_command, root),
                targets.cmake,
                root,
                2,
                lambda _path: [_BlankPassStep("cmake")],
            )
        )

    if targets.python:
        plans.append(
            _plan_formatter(
                BLACK,
                partial(python_command, root),
                targets.python,
                root,
                3,
                lambda _path: [_BlankPassStep("python")],
            )
        )

    for parser_index, parser in enumerate(sorted(targets.prettier)):
        files = targets.prettier[parser]

        checks = (
            dict(zip(files, io_pool.map(check_json, files)))
            if parser == "json" and files
            else {}
        )

        validate = checks.__getitem__ if checks else None

        plans.append(
            _plan_formatter(
                PRETTIER,
                partial(prettier_command, prettier_executable, parser),
                files,
                root,
                4 + parser_index,
                lambda _path: [],
                validate=validate,
                tool_limit=prettier_limit,
            )
        )

    # All plans are ready before a single tool is launched.
    outcomes: list[_Outcome] = [outcome for plan in plans for outcome in plan.outcomes]
    all_batches = [batch for plan in plans for batch in plan.batches]

    post_jobs: list[tuple[Path, list[_PPStep], _OutcomeKey]] = [
        job for plan in plans for job in plan.direct_post
    ]

    if all_batches:
        # Batches discard their output, so capturing pipes only adds overhead.
        batch_jobs = [
            (batch.command, root, batch.limit, False) for batch in all_batches
        ]

        batch_results = list(io_pool.map(_run_batch_task, batch_jobs))

        rerun_jobs: list[tuple[_BatchCtx, Path, int, list[_PPStep]]] = []

        for batch, (code, _output) in zip(all_batches, batch_results):
            if code == 0:
                for path, index, steps in zip(
                    batch.paths, batch.file_indices, batch.steps
                ):
                    post_jobs.append(
                        (path, steps, (1, batch.group_ord, batch.batch_index, index, 0))
                    )
            else:
                for path, index, steps in zip(
                    batch.paths, batch.file_indices, batch.steps
                ):
                    rerun_jobs.append((batch, path, index, steps))

        if rerun_jobs:
            # Per-file reruns need their output to report the exact error.
            rerun_task_jobs = [
                (batch.command_for([path]), root, batch.limit, True)
                for batch, path, _index, _steps in rerun_jobs
            ]

            rerun_results = list(io_pool.map(_run_batch_task, rerun_task_jobs))

            for (batch, path, index, steps), (code, output) in zip(
                rerun_jobs, rerun_results
            ):
                if code != 0:
                    message = output.strip()

                    text = (
                        f"! {batch.tool} could not process {path}:\n{message}\n"
                        if message
                        else None
                    )

                    outcomes.append(
                        _Outcome(
                            (1, batch.group_ord, batch.batch_index, index, 0),
                            path,
                            True,
                            text,
                        )
                    )
                else:
                    post_jobs.append(
                        (path, steps, (1, batch.group_ord, batch.batch_index, index, 0))
                    )

    return outcomes, post_jobs
