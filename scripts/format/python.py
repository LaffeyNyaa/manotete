from __future__ import annotations

from format.constants import (
    BLANK_LINE,
    DEFINITION_BLOCK,
    PYTHON_CHAIN_KEYWORDS,
    PYTHON_DEFINITION_KEYWORDS,
    PYTHON_LITERAL_CONSTRUCTS,
    STATEMENT_BLOCK,
)

from format.lexer import (
    _blank_quoted,
    _blank_until,
    _bracket_change,
    _build_unit,
    _identifier,
)

from format.model import _Blocks, _FileState, _Masked, _PyLine, _PyScope, _Unit


def _read_python(text: str) -> _FileState:
    """Split Python ``text`` into lines and mask comments and string literals."""
    lines = text.split("\n")
    masked = _mask_python_lines(lines)

    return _FileState(
        lines=lines,
        codes=masked.codes,
        frozen=masked.frozen,
        open_ends=masked.open_ends,
        literal=masked.literal,
    )


def _mask_python_lines(lines: list[str]) -> _Masked:
    """Blank out Python comments, string literals and docstrings."""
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
                state, position, closer = _enter_python_construct(
                    line, position, masked
                )

                continue

            if state == "comment":
                masked.append(BLANK_LINE * (len(line) - position))
                state, position = "code", len(line)
                continue

            if state == "string":
                position, closed = _blank_quoted(line, position, closer, masked)
            else:
                position, closed = _blank_until(line, position, closer, masked)

            if closed:
                state = "code"

        if state != "code":
            open_ends.add(index)

        if interior:
            frozen.add(index)

            if started_in in PYTHON_LITERAL_CONSTRUCTS:
                literal.add(index)

        codes.append("".join(masked))

    return _Masked(codes=codes, frozen=frozen, open_ends=open_ends, literal=literal)


def _enter_python_construct(
    line: str, index: int, masked: list[str]
) -> tuple[str, int, str]:
    """Enter the Python comment or literal starting at ``index``."""
    tail = line[index:]

    if tail.startswith("#"):
        return "comment", index, ""

    for quote in ('"""', "'''"):
        if tail.startswith(quote):
            masked.append(BLANK_LINE * 3)
            return "docstring", index + 3, quote

    if tail[:1] in ('"', "'"):
        masked.append(BLANK_LINE)
        return "string", index + 1, tail[0]

    masked.append(line[index])
    return "code", index + 1, ""


def _python_logical_lines(state: _FileState) -> list[_PyLine]:
    """Group the file's physical lines into the logical lines Python statements use."""
    logical: list[_PyLine] = []
    depth = 0
    indent = 0
    start: int | None = None
    last = 0

    for index, code in enumerate(state.codes):
        if start is None:
            if not code.strip():
                continue

            start = index
            indent = len(code) - len(code.lstrip())
            depth = 0

        depth += _bracket_change(code)
        last = index

        if depth > 0 or index in state.open_ends or code.rstrip().endswith("\\"):
            continue

        logical.append(_PyLine(start=start, end=index, indent=indent))
        start = None

    if start is not None:
        logical.append(_PyLine(start=start, end=last, indent=indent))

    return logical


def _scan_python_units(state: _FileState) -> tuple[list[_Unit], _Blocks]:
    """Find Python statements and merge compound blocks with their indented bodies."""
    logical = _python_logical_lines(state)
    spans: list[tuple[int, int, bool]] = []
    blocks = _Blocks()
    stack: list[_PyScope] = []
    tail: int | None = None

    for position, line in enumerate(logical):
        name = _identifier(state.codes[line.start])

        while stack and line.indent <= stack[-1].indent:
            if _continues_python_scope(stack[-1], name, line.indent):
                break

            _close_python_scope(stack.pop(), tail, spans, blocks)

        following = logical[position + 1] if position + 1 < len(logical) else None
        definition = name in PYTHON_DEFINITION_KEYWORDS

        if _opens_python_body(state, line, following):
            kind = DEFINITION_BLOCK if definition else STATEMENT_BLOCK

            chained = bool(stack) and _continues_python_scope(
                stack[-1], name, line.indent
            )

            if chained:
                blocks.closes[line.start] = kind
            else:
                stack.append(_PyScope(kind=kind, start=line.start, indent=line.indent))

            blocks.opens[line.end] = kind
        else:
            spans.append((line.start, line.end, definition))

        tail = line.end

    while stack:
        _close_python_scope(stack.pop(), tail, spans, blocks)

    units = [
        _build_unit(state, start, end, definition) for start, end, definition in spans
    ]

    return units, blocks


def _continues_python_scope(scope: _PyScope, name: str, indent: int) -> bool:
    """Return True when ``name`` is a keyword continuing an open block."""
    return (
        name in PYTHON_CHAIN_KEYWORDS
        and indent == scope.indent
        and scope.kind == STATEMENT_BLOCK
    )


def _close_python_scope(
    scope: _PyScope,
    tail: int | None,
    spans: list[tuple[int, int, bool]],
    blocks: _Blocks,
) -> None:
    """Record the merged unit a dedented Python block ends."""
    definition = scope.kind == DEFINITION_BLOCK
    spans.append((scope.start, scope.start if tail is None else tail, definition))


def _opens_python_body(
    state: _FileState, line: _PyLine, following: _PyLine | None
) -> bool:
    """Return True when a logical line is a header whose body is indented."""
    if following is None or following.indent <= line.indent:
        return False

    return state.codes[line.end].rstrip().endswith(":")
