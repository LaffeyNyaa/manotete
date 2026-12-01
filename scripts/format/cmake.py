from __future__ import annotations

from format.constants import (
    BLANK_LINE,
    CMAKE_BLOCK_CLOSERS,
    CMAKE_BLOCK_COMMANDS,
    CMAKE_BLOCK_OPENERS,
    CMAKE_BRACKET_ARGUMENT,
    CMAKE_DEFINITION_OPENERS,
    CMAKE_LITERAL_CONSTRUCTS,
    CMAKE_STATEMENT_BRANCHES,
    DEFINITION_BLOCK,
    STATEMENT_BLOCK,
)

from format.lexer import _blank_quoted, _blank_until, _build_unit, _identifier
from format.model import _Blocks, _CmakeScope, _FileState, _Masked, _Unit


def _read_cmake(text: str) -> _FileState:
    """Split CMake ``text`` into lines and mask what the pass must not see."""
    lines = text.split("\n")
    masked = _mask_cmake_lines(lines)

    return _FileState(
        lines=lines,
        codes=masked.codes,
        frozen=masked.frozen,
        open_ends=masked.open_ends,
        literal=masked.literal,
    )


def _mask_cmake_lines(lines: list[str]) -> _Masked:
    """Blank out CMake comments, quoted strings and bracket arguments."""
    codes: list[str] = []
    frozen: set[int] = set()
    open_ends: set[int] = set()
    literal: set[int] = set()
    state = "code"
    closer = ""

    for index, line in enumerate(lines):
        started_in = state
        interior = started_in != "code"
        masked: list[str] = []
        position = 0

        while position < len(line):
            if state == "code":
                state, position, closer = _enter_cmake_construct(line, position, masked)
                continue

            if state == "quoted":
                position, closed = _blank_quoted(line, position, '"', masked)
            else:
                position, closed = _blank_until(line, position, closer, masked)

            if closed:
                state = "code"

        if state != "code":
            open_ends.add(index)

        if interior:
            frozen.add(index)

            if started_in in CMAKE_LITERAL_CONSTRUCTS:
                literal.add(index)

        codes.append("".join(masked))

    return _Masked(codes=codes, frozen=frozen, open_ends=open_ends, literal=literal)


def _enter_cmake_construct(
    line: str, index: int, masked: list[str]
) -> tuple[str, int, str]:
    """Enter the CMake construct starting at ``index`` and report the new state."""
    tail = line[index:]

    if tail.startswith("#"):
        masked.append(BLANK_LINE * len(tail))
        return "code", len(line), ""

    if tail.startswith('"'):
        masked.append(BLANK_LINE)
        return "quoted", index + 1, ""

    bracket = CMAKE_BRACKET_ARGUMENT.match(tail)

    if bracket:
        masked.append(BLANK_LINE * len(bracket[0]))
        return "bracket", index + len(bracket[0]), f"]{bracket[1]}]"

    masked.append(line[index])
    return "code", index + 1, ""


def _scan_cmake_units(state: _FileState) -> tuple[list[_Unit], _Blocks]:
    """Find every CMake command, merging control blocks opener through closer."""
    spans: list[tuple[int, int, bool]] = []
    blocks = _Blocks()
    stack: list[_CmakeScope] = []
    depth = 0
    opened: int | None = None
    opener = ""

    for index, code in enumerate(state.codes):
        if not code.strip():
            continue

        name = _identifier(code) if depth == 0 else ""

        if stack and name in CMAKE_BLOCK_CLOSERS:
            _close_cmake_block(stack.pop(), index, spans, blocks)
        elif name in CMAKE_BLOCK_OPENERS:
            stack.append(_CmakeScope(kind=_cmake_kind(name), start=index))

        for char in code:
            if char == "(":
                if depth == 0:
                    opened = index
                    opener = name

                depth += 1
                continue

            if char != ")" or depth == 0:
                continue

            depth -= 1

            if depth or opened is None:
                continue

            if stack and opener in CMAKE_BLOCK_COMMANDS:
                stack[-1].heads.append(index)

                if opener in CMAKE_STATEMENT_BRANCHES:
                    stack[-1].branches.append(index)
            elif opener not in CMAKE_BLOCK_COMMANDS:
                spans.append((opened, index, False))

            opened = None
            opener = ""

    units = [
        _build_unit(state, start, end, definition) for start, end, definition in spans
    ]

    return units, blocks


def _close_cmake_block(
    scope: _CmakeScope,
    index: int,
    spans: list[tuple[int, int, bool]],
    blocks: _Blocks,
) -> None:
    """Record the merged unit a closer completes and the block edges it owns."""
    spans.append((scope.start, index, scope.kind == DEFINITION_BLOCK))
    blocks.closes[index] = scope.kind

    for head in scope.heads:
        blocks.opens[head] = scope.kind

    for branch in scope.branches:
        blocks.closes[branch] = scope.kind


def _cmake_kind(command: str) -> str:
    """Return whether a CMake block command opens a statement or a definition."""
    if command in CMAKE_DEFINITION_OPENERS:
        return DEFINITION_BLOCK

    return STATEMENT_BLOCK
