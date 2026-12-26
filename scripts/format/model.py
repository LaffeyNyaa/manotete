import collections.abc
import dataclasses
import pathlib
import threading


@dataclasses.dataclass
class _FileState:
    """One source file split into lines with the lexical facts the pass needs."""

    lines: list[str]
    codes: list[str]
    zone: set[int] = dataclasses.field(default_factory=set)
    frozen: set[int] = dataclasses.field(default_factory=set)
    doc_prefixes: tuple[str, ...] = ()
    open_ends: set[int] = dataclasses.field(default_factory=set)
    literal: set[int] = dataclasses.field(default_factory=set)


@dataclasses.dataclass
class _Masked:
    """Masked code lines plus the line indexes a language keeps protected."""

    codes: list[str]
    frozen: set[int] = dataclasses.field(default_factory=set)
    open_ends: set[int] = dataclasses.field(default_factory=set)
    literal: set[int] = dataclasses.field(default_factory=set)


@dataclasses.dataclass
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


@dataclasses.dataclass
class _Blocks:
    """Which line edges open or close a block, plus the body-shape facts.

    ``braces`` holds the spans of braced lists and ``wraps`` the lines where any
    expression delimiter opens or closes across lines; together they tell a data
    list's rows apart from its multi-line elements.

    ``expr_edges`` records the lines after which a delimiter is still open, so the
    blank sitting inside one statement's continuation can be judged illegal without
    the planner having to infer it from the statement-tear set.
    """

    opens: dict[int, str] = dataclasses.field(default_factory=dict)
    closes: dict[int, str] = dataclasses.field(default_factory=dict)
    continuations: set[int] = dataclasses.field(default_factory=set)
    pairs: list[tuple[int, int, bool]] = dataclasses.field(default_factory=list)
    tight: dict[int, int] = dataclasses.field(default_factory=dict)
    braces: set[tuple[int, int]] = dataclasses.field(default_factory=set)
    wraps: set[int] = dataclasses.field(default_factory=set)
    expr_edges: set[int] = dataclasses.field(default_factory=set)


def _no_list_gap(
    _state: _FileState, _blocks: _Blocks, _previous: int, _following: int
) -> bool:
    """Default: the format has no braced data list, so no blank is a list gap.

    Python and CMake lose blanks inside their brackets in their own external
    formatter, so a gap rule there would only fight it.
    """
    return False


def _no_row_gap(
    _state: _FileState, _blocks: _Blocks, _previous: int, _following: int
) -> bool:
    """Default: the format never protects a blank inside a statement's continuation.

    Only a braced data list keeps an author's blank between two rows, and neither
    Python nor CMake has one: their own external formatter already decides the
    spacing inside their brackets, so this must not claim any gap as protected.
    """
    return False


def _no_flat_bodies(
    _state: _FileState,
    _units: list[_Unit],
    _blocks: _Blocks,
    _inserts: set[int],
) -> dict[int, int]:
    """Default: the format has no class or struct bodies to flatten."""
    return {}


@dataclasses.dataclass(frozen=True)
class _Rules:
    """The language-specific hooks the shared blank-line planner runs on."""

    read: collections.abc.Callable[[str], _FileState]
    units: collections.abc.Callable[[_FileState], tuple[list[_Unit], _Blocks]]
    top: collections.abc.Callable[[_FileState, _Blocks, int], bool]
    tail: collections.abc.Callable[[_FileState, _Blocks, int], bool]
    open_edge: collections.abc.Callable[[_FileState, _Blocks, int], bool]
    close_edge: collections.abc.Callable[[_FileState, _Blocks, int], bool]

    list_gap: collections.abc.Callable[[_FileState, _Blocks, int, int], bool] = (
        _no_list_gap
    )

    row_gap: collections.abc.Callable[[_FileState, _Blocks, int, int], bool] = (
        _no_row_gap
    )

    flat_bodies: collections.abc.Callable[
        [_FileState, list[_Unit], _Blocks, set[int]], dict[int, int]
    ] = _no_flat_bodies


@dataclasses.dataclass
class _Targets:
    """The files each stage of one run works on."""

    clang: list[pathlib.Path] = dataclasses.field(default_factory=list)
    shader: list[pathlib.Path] = dataclasses.field(default_factory=list)
    cmake: list[pathlib.Path] = dataclasses.field(default_factory=list)
    python: list[pathlib.Path] = dataclasses.field(default_factory=list)
    prettier: dict[str, list[pathlib.Path]] = dataclasses.field(default_factory=dict)
    text: list[pathlib.Path] = dataclasses.field(default_factory=list)
    text_data: dict[pathlib.Path, bytes] = dataclasses.field(default_factory=dict)
    skipped: int = 0

    def groups(self) -> list[list[pathlib.Path]]:
        """Return every formatter group in the order their stages run."""
        return [
            self.clang,
            self.shader,
            self.cmake,
            self.python,
            *[self.prettier[parser] for parser in sorted(self.prettier)],
        ]


@dataclasses.dataclass(frozen=True)
class _BlankPassStep:
    """A data-only blank-line post-pass; ``rules_key`` indexes ``_RULES_BY_KEY``."""

    rules_key: str


_PPStep = _BlankPassStep


# (phase, group_ord, batch_idx, file_idx, seq). Every file contributes at most
# one message per phase, so sorting by this key rebuilds the serial stderr order.
_OutcomeKey = tuple[int, int, int, int, int]


@dataclasses.dataclass
class _Outcome:
    """One file's deterministic result, collected for the parent to emit."""

    key: _OutcomeKey
    path: pathlib.Path
    failed: bool
    message: str | None


@dataclasses.dataclass
class _BatchCtx:
    """One preflighted batch and everything needed to run and attribute it."""

    tool: str
    group_ord: int
    batch_index: int
    paths: list[pathlib.Path]
    file_indices: list[int]
    steps: list[list[_PPStep]]
    command: list[str]
    command_for: collections.abc.Callable[[list[pathlib.Path]], list[str]]
    limit: threading.Semaphore | None


@dataclasses.dataclass
class _StagePlan:
    """The work one group contributes before any external tool is launched."""

    outcomes: list[_Outcome]
    batches: list[_BatchCtx]
    direct_post: list[tuple[pathlib.Path, list[_PPStep], _OutcomeKey]]


@dataclasses.dataclass
class _FinalJob:
    """One file's fused post-pass: blank-line steps plus both outcome slots."""

    path: pathlib.Path
    steps: list[_PPStep]
    before_key: _OutcomeKey | None
    newline_key: _OutcomeKey


@dataclasses.dataclass
class _FinalResult:
    """Fused outcomes plus the byte snapshots the final classification needs."""

    before_outcome: _Outcome | None
    newline_outcome: _Outcome
    before_newline: bytes | None
    final: bytes | None


@dataclasses.dataclass
class _CmakeScope:
    """An open CMake control or definition block awaiting its closer."""

    kind: str
    start: int
    heads: list[int] = dataclasses.field(default_factory=list)
    branches: list[int] = dataclasses.field(default_factory=list)


@dataclasses.dataclass
class _PyLine:
    """One Python logical line and the indentation it begins at."""

    start: int
    end: int
    indent: int


@dataclasses.dataclass
class _PyScope:
    """An open Python block awaiting the dedent that closes it."""

    kind: str
    start: int
    indent: int


@dataclasses.dataclass
class _Cursor:
    """Delimiter stack and pending statement starts used while scanning."""

    delims: list[str] = dataclasses.field(default_factory=list)
    delim_lines: list[int] = dataclasses.field(default_factory=list)
    pending: list[int | None] = dataclasses.field(default_factory=lambda: [None])
    closed_at: dict[int, int] = dataclasses.field(default_factory=dict)
    regions: list[int] = dataclasses.field(default_factory=list)
    units: list[tuple[int, int]] = dataclasses.field(default_factory=list)
    frames: list[str] = dataclasses.field(default_factory=list)
    body_stack: list[tuple[int, bool]] = dataclasses.field(default_factory=list)
    blocks: _Blocks = dataclasses.field(default_factory=_Blocks)
