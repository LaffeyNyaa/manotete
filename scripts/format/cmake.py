import format.constants
import format.lexer
import format.model


def _read_cmake(text: str) -> format.model._FileState:
    """Split CMake ``text`` into lines and mask what the pass must not see."""
    lines = text.split("\n")
    masked = _mask_cmake_lines(lines)

    return format.model._FileState(
        lines=lines,
        codes=masked.codes,
        frozen=masked.frozen,
        open_ends=masked.open_ends,
        literal=masked.literal,
    )


def _mask_cmake_lines(lines: list[str]) -> format.model._Masked:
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
                position, closed = format.lexer._blank_quoted(
                    line, position, '"', masked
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

            if started_in in format.constants.CMAKE_LITERAL_CONSTRUCTS:
                literal.add(index)

        codes.append("".join(masked))

    return format.model._Masked(
        codes=codes, frozen=frozen, open_ends=open_ends, literal=literal
    )


def _enter_cmake_construct(
    line: str, index: int, masked: list[str]
) -> tuple[str, int, str]:
    """Enter the CMake construct starting at ``index`` and report the new state."""
    tail = line[index:]

    if tail.startswith("#"):
        masked.append(format.constants.BLANK_LINE * len(tail))
        return "code", len(line), ""

    if tail.startswith('"'):
        masked.append(format.constants.BLANK_LINE)
        return "quoted", index + 1, ""

    bracket = format.constants.CMAKE_BRACKET_ARGUMENT.match(tail)

    if bracket:
        masked.append(format.constants.BLANK_LINE * len(bracket[0]))
        return "bracket", index + len(bracket[0]), f"]{bracket[1]}]"

    masked.append(line[index])
    return "code", index + 1, ""


def _scan_cmake_units(
    state: format.model._FileState,
) -> tuple[list[format.model._Unit], format.model._Blocks]:
    """Find every CMake command, merging control blocks opener through closer."""
    spans: list[tuple[int, int, bool]] = []
    blocks = format.model._Blocks()
    stack: list[format.model._CmakeScope] = []
    depth = 0
    opened: int | None = None
    opener = ""

    for index, code in enumerate(state.codes):
        if not code.strip():
            continue

        name = format.lexer._identifier(code) if depth == 0 else ""

        if stack and name in format.constants.CMAKE_BLOCK_CLOSERS:
            _close_cmake_block(stack.pop(), index, spans, blocks)
        elif name in format.constants.CMAKE_BLOCK_OPENERS:
            stack.append(format.model._CmakeScope(kind=_cmake_kind(name), start=index))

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

            if stack and opener in format.constants.CMAKE_BLOCK_COMMANDS:
                stack[-1].heads.append(index)

                if opener in format.constants.CMAKE_STATEMENT_BRANCHES:
                    stack[-1].branches.append(index)
            elif opener not in format.constants.CMAKE_BLOCK_COMMANDS:
                spans.append((opened, index, False))

            opened = None
            opener = ""

    units = [
        format.lexer._build_unit(state, start, end, definition)
        for start, end, definition in spans
    ]

    return units, blocks


def _close_cmake_block(
    scope: format.model._CmakeScope,
    index: int,
    spans: list[tuple[int, int, bool]],
    blocks: format.model._Blocks,
) -> None:
    """Record the merged unit a closer completes and the block edges it owns."""
    spans.append((scope.start, index, scope.kind == format.constants.DEFINITION_BLOCK))
    blocks.closes[index] = scope.kind

    for head in scope.heads:
        blocks.opens[head] = scope.kind

    for branch in scope.branches:
        blocks.closes[branch] = scope.kind


def _cmake_kind(command: str) -> str:
    """Return whether a CMake block command opens a statement or a definition."""
    if command in format.constants.CMAKE_DEFINITION_OPENERS:
        return format.constants.DEFINITION_BLOCK

    return format.constants.STATEMENT_BLOCK
