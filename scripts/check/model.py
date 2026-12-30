import dataclasses
import pathlib


@dataclasses.dataclass(frozen=True)
class _Violation:
    """One rule infraction tied to a repository-relative file and line."""

    path: str
    line: int
    rule: str
    message: str


@dataclasses.dataclass(frozen=True)
class _Token:
    """One C token with its source position."""

    kind: str
    text: str
    line: int


@dataclasses.dataclass(frozen=True)
class _Comment:
    """One comment with its raw text and byte span."""

    kind: str
    text: str
    line: int
    doc: bool
    start: int
    end: int


@dataclasses.dataclass(frozen=True)
class _Directive:
    """One preprocessor directive with its merged arguments."""

    name: str
    line: int
    arguments: str
    raw_line: str


@dataclasses.dataclass(frozen=True)
class _Include:
    """One parsed include directive."""

    line: int
    name: str
    angle: bool


@dataclasses.dataclass
class _Source:
    """One parsed C or header source file."""

    path: str
    is_header: bool
    text: str
    lines: list[str]
    tokens: list[_Token]
    comments: list[_Comment]
    directives: list[_Directive]
    includes: list[_Include]


@dataclasses.dataclass
class _Scan:
    """The full result of one repository scan."""

    violations: list[_Violation]
    files_checked: int


@dataclasses.dataclass
class _Context:
    """Repository facts the include rules need."""

    root: pathlib.Path
    headers: set[str]
