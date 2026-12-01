from __future__ import annotations
from collections.abc import Callable
from dataclasses import dataclass, field
from pathlib import Path
from threading import Semaphore


@dataclass
class _FileState:
    """One source file split into lines with the lexical facts the pass needs."""

    lines: list[str]
    codes: list[str]
    zone: set[int] = field(default_factory=set)
    frozen: set[int] = field(default_factory=set)
    doc_prefixes: tuple[str, ...] = ()
    open_ends: set[int] = field(default_factory=set)
    literal: set[int] = field(default_factory=set)


@dataclass
class _Masked:
    """Masked code lines plus the line indexes a language keeps protected."""

    codes: list[str]
    frozen: set[int] = field(default_factory=set)
    open_ends: set[int] = field(default_factory=set)
    literal: set[int] = field(default_factory=set)


@dataclass
class _Unit:
    """A statement span, its attached comment group and its shape."""

    start: int
    end: int
    head: int
    doc: bool
    definition: bool

    @property
    def multiline(self) -> bool:
        """Return True when the statement needs blank lines around it."""
        return self.end > self.start or self.doc


@dataclass
class _Blocks:
    """Which line edges open or close a control statement or a definition body."""

    opens: dict[int, str] = field(default_factory=dict)
    closes: dict[int, str] = field(default_factory=dict)


@dataclass(frozen=True)
class _Rules:
    """The language-specific hooks the shared blank-line planner runs on."""

    read: Callable[[str], _FileState]
    units: Callable[[_FileState], tuple[list[_Unit], _Blocks]]
    top: Callable[[_FileState, _Blocks, int], bool]
    tail: Callable[[_FileState, _Blocks, int], bool]
    open_edge: Callable[[_FileState, _Blocks, int], bool]
    close_edge: Callable[[_FileState, _Blocks, int], bool]


@dataclass
class _Targets:
    """The files each stage of one run works on."""

    clang: list[Path] = field(default_factory=list)
    shader: list[Path] = field(default_factory=list)
    cmake: list[Path] = field(default_factory=list)
    python: list[Path] = field(default_factory=list)
    prettier: dict[str, list[Path]] = field(default_factory=dict)
    text: list[Path] = field(default_factory=list)
    skipped: int = 0

    def groups(self) -> list[list[Path]]:
        """Return every formatter group in the order their stages run."""
        return [
            self.clang,
            self.shader,
            self.cmake,
            self.python,
            *[self.prettier[parser] for parser in sorted(self.prettier)],
        ]


@dataclass(frozen=True)
class _BlankPassStep:
    """A data-only blank-line post-pass; ``rules_key`` indexes ``_RULES_BY_KEY``."""

    rules_key: str


_PPStep = _BlankPassStep


# (phase, group_ord, batch_idx, file_idx, seq). Every file contributes at most
# one message per phase, so sorting by this key rebuilds the serial stderr order.
_OutcomeKey = tuple[int, int, int, int, int]


@dataclass
class _Outcome:
    """One file's deterministic result, collected for the parent to emit."""

    key: _OutcomeKey
    path: Path
    failed: bool
    message: str | None


@dataclass
class _BatchCtx:
    """One preflighted batch and everything needed to run and attribute it."""

    tool: str
    group_ord: int
    batch_index: int
    paths: list[Path]
    file_indices: list[int]
    steps: list[list[_PPStep]]
    command: list[str]
    command_for: Callable[[list[Path]], list[str]]
    limit: Semaphore | None


@dataclass
class _StagePlan:
    """The work one group contributes before any external tool is launched."""

    outcomes: list[_Outcome]
    batches: list[_BatchCtx]
    direct_post: list[tuple[Path, list[_PPStep], _OutcomeKey]]


@dataclass
class _FinalJob:
    """One file's fused post-pass: blank-line steps plus both outcome slots."""

    path: Path
    steps: list[_PPStep]
    before_key: _OutcomeKey | None
    newline_key: _OutcomeKey


@dataclass
class _FinalResult:
    """Fused outcomes plus the byte snapshots the final classification needs."""

    before_outcome: _Outcome | None
    newline_outcome: _Outcome
    before_newline: bytes | None
    final: bytes | None


@dataclass
class _CmakeScope:
    """An open CMake control or definition block awaiting its closer."""

    kind: str
    start: int
    heads: list[int] = field(default_factory=list)
    branches: list[int] = field(default_factory=list)


@dataclass
class _PyLine:
    """One Python logical line and the indentation it begins at."""

    start: int
    end: int
    indent: int


@dataclass
class _PyScope:
    """An open Python block awaiting the dedent that closes it."""

    kind: str
    start: int
    indent: int


@dataclass
class _Cursor:
    """Delimiter stack and pending statement starts used while scanning."""

    delims: list[str] = field(default_factory=list)
    pending: list[int | None] = field(default_factory=lambda: [None])
    closed_at: dict[int, int] = field(default_factory=dict)
    regions: list[int] = field(default_factory=list)
    units: list[tuple[int, int]] = field(default_factory=list)
    frames: list[str] = field(default_factory=list)
    blocks: _Blocks = field(default_factory=_Blocks)
