import format.constants
import format.lexer
import format.model


def _read_python(text: str) -> format.model._FileState:
    """Split Python ``text`` into lines and mask comments and string literals."""
    lines = text.split("\n")
    masked = _mask_python_lines(lines)

    return format.model._FileState(
        lines=lines,
        codes=masked.codes,
        frozen=masked.frozen,
        open_ends=masked.open_ends,
        literal=masked.literal,
    )


def _mask_python_lines(lines: list[str]) -> format.model._Masked:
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
                masked.append(format.constants.BLANK_LINE * (len(line) - position))
                state, position = "code", len(line)
                continue

            if state == "string":
                position, closed = format.lexer._blank_quoted(
                    line, position, closer, masked
                )
            else:
                position, closed = format.lexer._blank_until(
                    line, position, closer, masked
                )

            if closed:
                state = "code"

        if state != "code":
            open_ends.add(index)

        if interior:
            frozen.add(index)

            if started_in in format.constants.PYTHON_LITERAL_CONSTRUCTS:
                literal.add(index)

        codes.append("".join(masked))

    return format.model._Masked(
        codes=codes, frozen=frozen, open_ends=open_ends, literal=literal
    )


def _enter_python_construct(
    line: str, index: int, masked: list[str]
) -> tuple[str, int, str]:
    """Enter the Python comment or literal starting at ``index``."""
    tail = line[index:]

    if tail.startswith("#"):
        return "comment", index, ""

    for quote in ('"""', "'''"):
        if tail.startswith(quote):
            masked.append(format.constants.BLANK_LINE * 3)
            return "docstring", index + 3, quote

    if tail[:1] in ('"', "'"):
        masked.append(format.constants.BLANK_LINE)
        return "string", index + 1, tail[0]

    masked.append(line[index])
    return "code", index + 1, ""


def _python_logical_lines(state: format.model._FileState) -> list[format.model._PyLine]:
    """Group the file's physical lines into the logical lines Python statements use."""
    logical: list[format.model._PyLine] = []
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

        depth += format.lexer._bracket_change(code)
        last = index

        if depth > 0 or index in state.open_ends or code.rstrip().endswith("\\"):
            continue

        logical.append(format.model._PyLine(start=start, end=index, indent=indent))
        start = None

    if start is not None:
        logical.append(format.model._PyLine(start=start, end=last, indent=indent))

    return logical


def _scan_python_units(
    state: format.model._FileState,
) -> tuple[list[format.model._Unit], format.model._Blocks]:
    """Find Python statements and merge compound blocks with their indented bodies."""
    logical = _python_logical_lines(state)
    spans: list[tuple[int, int, bool]] = []
    blocks = format.model._Blocks()
    stack: list[format.model._PyScope] = []
    tail: int | None = None

    for position, line in enumerate(logical):
        name = format.lexer._identifier(state.codes[line.start])

        while stack and line.indent <= stack[-1].indent:
            if _continues_python_scope(stack[-1], name, line.indent):
                break

            _close_python_scope(stack.pop(), tail, spans, blocks)

        following = logical[position + 1] if position + 1 < len(logical) else None
        definition = name in format.constants.PYTHON_DEFINITION_KEYWORDS

        if _opens_python_body(state, line, following):
            kind = (
                format.constants.DEFINITION_BLOCK
                if definition
                else format.constants.STATEMENT_BLOCK
            )

            chained = bool(stack) and _continues_python_scope(
                stack[-1], name, line.indent
            )

            if chained:
                blocks.closes[line.start] = kind
            else:
                stack.append(
                    format.model._PyScope(
                        kind=kind, start=line.start, indent=line.indent
                    )
                )

            blocks.opens[line.end] = kind
        else:
            spans.append((line.start, line.end, definition))

        tail = line.end

    while stack:
        _close_python_scope(stack.pop(), tail, spans, blocks)

    units = [
        format.lexer._build_unit(state, start, end, definition)
        for start, end, definition in spans
    ]

    return units, blocks


def _continues_python_scope(
    scope: format.model._PyScope, name: str, indent: int
) -> bool:
    """Return True when ``name`` is a keyword continuing an open block."""
    return (
        name in format.constants.PYTHON_CHAIN_KEYWORDS
        and indent == scope.indent
        and scope.kind == format.constants.STATEMENT_BLOCK
    )


def _close_python_scope(
    scope: format.model._PyScope,
    tail: int | None,
    spans: list[tuple[int, int, bool]],
    blocks: format.model._Blocks,
) -> None:
    """Record the merged unit a dedented Python block ends."""
    definition = scope.kind == format.constants.DEFINITION_BLOCK
    spans.append((scope.start, scope.start if tail is None else tail, definition))


def _opens_python_body(
    state: format.model._FileState,
    line: format.model._PyLine,
    following: format.model._PyLine | None,
) -> bool:
    """Return True when a logical line is a header whose body is indented."""
    if following is None or following.indent <= line.indent:
        return False

    return state.codes[line.end].rstrip().endswith(":")
