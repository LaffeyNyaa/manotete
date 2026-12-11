import dataclasses
import pathlib


@dataclasses.dataclass(frozen=True, order=True)
class Finding:
    """One project-code diagnostic, ranked so reports sort by location."""

    path: pathlib.Path
    line: int
    column: int
    level: str
    message: str

    def label(self) -> str:
        return f"[{self.level}]"

    def text(self) -> str:
        return f"{self.path.as_posix()}:{self.line}:{self.column}: {self.message}"


@dataclasses.dataclass
class UnitResult:
    """One translation unit's clang-tidy exit state and kept findings."""

    source: pathlib.Path
    returncode: int
    findings: list[Finding] = dataclasses.field(default_factory=list)
    failure: str = ""
