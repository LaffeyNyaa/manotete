import format.constants
import format.lexer
import format.model


def _read_cpp(text: str) -> format.model._FileState:
    """Split C/C++ ``text`` into lines and record every lexical fact the pass needs."""
    lines = text.split("\n")
    masked = _mask_code_lines(lines)
    directives = format.lexer._frozen_directives(masked.codes)

    return format.model._FileState(
        lines=lines,
        codes=masked.codes,
        zone=format.lexer._format_off_zones(lines),
        frozen=masked.frozen | directives[0],
        open_ends=masked.open_ends | directives[1],
        doc_prefixes=format.constants.CPP_DOC_PREFIXES,
        literal=masked.literal,
    )


def _mask_code_lines(lines: list[str]) -> format.model._Masked:
    """Blank out comments and literals so only code characters survive."""
    codes: list[str] = []
    frozen: set[int] = set()
    open_ends: set[int] = set()
    literal: set[int] = set()
    state = "code"
    closer = ""

    for index, line in enumerate(lines):
        started_in = state
        interior = started_in in format.constants.CPP_MULTI_LINE_CONSTRUCTS

        if state in {"string", "char"}:
            state = "code"

        masked: list[str] = []
        position = 0

        while position < len(line):
            if state == "code":
                state, position, closer = _enter_construct(line, position, masked)
            elif state == "block":
                position, closed = format.lexer._blank_until(
                    line, position, "*/", masked
                )

                if closed:
                    state = "code"
            elif state == "raw":
                position, closed = format.lexer._blank_until(
                    line, position, closer, masked
                )

                if closed:
                    state = "code"
            else:
                quote = '"' if state == "string" else "'"

                position, _closed = format.lexer._blank_quoted(
                    line, position, quote, masked
                )

                state = "code"

        if interior:
            frozen.add(index)

            if started_in == "raw":
                literal.add(index)

        if state in format.constants.CPP_MULTI_LINE_CONSTRUCTS:
            open_ends.add(index)

        codes.append("".join(masked))

    return format.model._Masked(
        codes=codes, frozen=frozen, open_ends=open_ends, literal=literal
    )


def _enter_construct(line: str, index: int, masked: list[str]) -> tuple[str, int, str]:
    """Enter the construct starting at ``index`` and report the new state."""
    tail = line[index:]

    if tail.startswith("//"):
        masked.append(format.constants.BLANK_LINE * len(tail))
        return "code", len(line), ""

    if tail.startswith("/*"):
        masked.append(format.constants.BLANK_LINE * 2)
        return "block", index + 2, ""

    if tail.startswith('"') and line[index - 1 : index] == "R":
        opened = tail.find("(")

        if opened > 0 and _is_raw_delimiter(tail[1:opened]):
            masked.append(format.constants.BLANK_LINE * (opened + 1))
            return "raw", index + opened + 1, f'){tail[1:opened]}"'

    char = line[index]

    if char == '"':
        masked.append(format.constants.BLANK_LINE)
        return "string", index + 1, ""

    if char == "'":
        if _is_digit_separator(line, index):
            masked.append(char)
            return "code", index + 1, ""

        masked.append(format.constants.BLANK_LINE)
        return "char", index + 1, ""

    masked.append(char)
    return "code", index + 1, ""


def _is_digit_separator(line: str, index: int) -> bool:
    """Return True when the apostrophe at ``index`` is a numeric digit separator.

    ``30'000``, ``0xF'42'42`` use ``'`` inside a number. A character literal's
    opening quote, by contrast, is never preceded by a digit: its left neighbour
    is an operator, a space, or a literal prefix (``L``, ``u``, ``U``, ``u8``).
    Walking the number-continuation run leftward, the run only counts when it
    starts on a digit and the char before it is not a literal prefix.
    """
    digits = format.constants.DIGIT_SEPARATOR_RUN
    start = index

    while start > 0 and line[start - 1] in digits:
        start -= 1

    if start == index or not line[start].isdigit():
        return False

    return start == 0 or line[start - 1] not in format.constants.CHAR_LITERAL_PREFIXES


def _is_raw_delimiter(delimiter: str) -> bool:
    """Return True when the raw string delimiter is a plain identifier."""
    return all(char.isalnum() or char == "_" for char in delimiter)


def _cpp_top(
    state: format.model._FileState, _blocks: format.model._Blocks, index: int
) -> bool:
    """Return True when the C++ unit right below ``index`` sits at a block top."""
    code = state.codes[index]

    if format.lexer._opens_block(code) or format.lexer._is_label(code):
        return True

    if format.lexer._is_preprocessor(code):
        return (
            format.lexer._preprocessor_name(code)
            in format.constants.PREPROCESSOR_OPENERS
            | format.constants.PREPROCESSOR_BRANCHES
        )

    return code.strip() in format.constants.TOP_KEYWORDS


def _cpp_tail(
    state: format.model._FileState, _blocks: format.model._Blocks, index: int
) -> bool:
    """Return True when the C++ unit right above ``index`` sits at a block tail."""
    code = state.codes[index]

    if format.lexer._closes_block(code) or format.lexer._is_label(code):
        return True

    if not format.lexer._is_preprocessor(code):
        return False

    name = format.lexer._preprocessor_name(code)

    return (
        name
        in format.constants.PREPROCESSOR_OPENERS
        | format.constants.PREPROCESSOR_BRANCHES
        | {format.constants.PREPROCESSOR_CLOSER}
    )


def _cpp_open_edge(
    state: format.model._FileState, blocks: format.model._Blocks, index: int
) -> bool:
    """Return True when ``index`` is a control brace that opens a C++ block."""
    control = blocks.opens.get(index) == format.constants.STATEMENT_BLOCK
    return format.lexer._opens_block(state.codes[index]) and control


def _cpp_close_edge(
    state: format.model._FileState, blocks: format.model._Blocks, index: int
) -> bool:
    """Return True when ``index`` is a control brace that closes a C++ block."""
    control = blocks.closes.get(index) == format.constants.STATEMENT_BLOCK
    return format.lexer._closes_block(state.codes[index]) and control


def _scan_cpp_units(
    state: format.model._FileState,
) -> tuple[list[format.model._Unit], format.model._Blocks]:
    """Find every statement span, nesting through blocks with a delimiter stack."""
    cursor = format.model._Cursor()

    for index, code in enumerate(state.codes):
        if not format.lexer._is_code(index, state):
            continue

        if format.lexer._is_preprocessor(code):
            _scan_preprocessor(code, index, cursor)
        else:
            _scan_code_line(state, code, index, cursor)

    for start in cursor.regions:
        cursor.units.append((start, len(state.codes) - 1))

    units = [format.lexer._build_unit(state, start, end) for start, end in cursor.units]
    _mark_tight_bodies(state, cursor.blocks, cursor.units)
    return units, cursor.blocks


def _mark_tight_bodies(
    state: format.model._FileState,
    blocks: format.model._Blocks,
    spans: list[tuple[int, int]],
) -> None:
    """Flag function and control bodies that hold a few one-line statements.

    A body this short stays tight: a blank line between its steps reads as a
    needless seam, so the deletion pass drops it. The rule needs every step to
    be one line, because a wrapped statement or a nested block already marks
    the seam as real structure. Definition bodies without a parameter list
    (namespaces, classes) keep their spacing.
    """
    owner: dict[int, int] = {}

    for start, end, _function in sorted(
        blocks.pairs, key=lambda pair: pair[0], reverse=True
    ):
        for line in range(start + 1, end):
            owner.setdefault(line, start)

    single = {start for start, end in spans if start == end}

    for start, end, function in blocks.pairs:
        if not function:
            continue

        body = [
            line
            for line in range(start + 1, end)
            if owner.get(line) == start and format.lexer._is_code(line, state)
        ]

        if 2 <= len(body) <= format.constants.TIGHT_BODY_MAX_STATEMENTS and all(
            line in single for line in body
        ):
            blocks.tight[start] = end


def _scan_preprocessor(code: str, index: int, cursor: format.model._Cursor) -> None:
    """Keep directives out of the statement stream but track ``#if`` regions."""
    cursor.pending[-1] = None
    name = format.lexer._preprocessor_name(code)

    if name in format.constants.PREPROCESSOR_OPENERS:
        cursor.regions.append(index)
    elif name == format.constants.PREPROCESSOR_CLOSER and cursor.regions:
        cursor.units.append((cursor.regions.pop(), index))


def _scan_code_line(
    state: format.model._FileState, code: str, index: int, cursor: format.model._Cursor
) -> None:
    """Feed one code line to the delimiter stack and close the units it ends."""
    for position, char in enumerate(code):
        if char in format.constants.OPENERS:
            _scan_opener(state, char, index, position, cursor)
        elif char in format.constants.CLOSERS:
            _scan_closer(char, index, code[position + 1 :], cursor)
        elif char == ";":
            _scan_separator(index, cursor)
        elif not char.isspace():
            _open_statement(index, cursor)

    if format.lexer._is_label(code):
        _close_statement(len(cursor.pending) - 1, index, cursor)

    if _line_continues(code, cursor):
        cursor.blocks.continuations.add(index)


def _line_continues(code: str, cursor: format.model._Cursor) -> bool:
    """Return True when the line leaves its statement open on the next line."""
    if cursor.pending[-1] is None:
        return False

    # Blanks between the elements of an initializer list separate table rows
    # on purpose, so they are not statement continuations.
    if any(d == format.constants.EXPR_BRACE for d in cursor.delims):
        return False

    if any(d != format.constants.BLOCK_BRACE for d in cursor.delims):
        return True

    return code.rstrip().endswith(format.constants.CONTINUATION_TOKENS)


def _is_scope_brace(state: format.model._FileState, index: int) -> bool:
    """Return True when the line holds nothing but an opening brace."""
    return state.codes[index].strip() == "{"


def _scan_opener(
    state: format.model._FileState,
    char: str,
    index: int,
    position: int,
    cursor: format.model._Cursor,
) -> None:
    """Push a delimiter and, unless it opens a block, the statement it belongs to."""
    if char != "{":
        cursor.delims.append(char)
        _open_statement(index, cursor)
        return

    if _is_block_brace(state, index, position, cursor):
        cursor.delims.append(format.constants.BLOCK_BRACE)
        scope = cursor.pending[-1] is None and _is_scope_brace(state, index)

        if scope:
            _open_statement(index, cursor)

        head = cursor.pending[-1]
        start = index if head is None else head
        header = " ".join(state.codes[start : index + 1])

        kind = format.constants.STATEMENT_BLOCK if scope else _block_kind(header)

        function = kind == format.constants.STATEMENT_BLOCK or "(" in header

        cursor.frames.append(kind)
        cursor.body_stack.append((index, function))
        cursor.blocks.opens[index] = kind
        cursor.pending.append(None)
        return

    cursor.delims.append(format.constants.EXPR_BRACE)
    _open_statement(index, cursor)


def _is_block_brace(
    state: format.model._FileState,
    index: int,
    position: int,
    cursor: format.model._Cursor,
) -> bool:
    """Return True when the brace opens a statement or definition body.

    A brace at the end of a line opens a body; a brace in the middle of a line
    only does so when it follows the closing delimiter of a signature, a lambda
    capture, or a control keyword (after dropping any trailing qualifiers). Any
    other mid-line brace is a braced list inside one expression.
    """
    code = state.codes[index]
    before = code[:position].rstrip()

    if not code.rstrip().endswith("{"):
        return bool(format.constants.BRACE_BODY_BEFORE.search(_drop_qualifiers(before)))

    return all(d == format.constants.BLOCK_BRACE for d in cursor.delims) or bool(
        format.constants.LAMBDA_PATTERN.search(code)
    )


def _drop_qualifiers(before: str) -> str:
    """Strip the trailing ref/const/noexcept tokens of a function signature."""
    while True:
        match = format.constants.BRACE_QUALIFIER.search(before)

        if match is None:
            return before

        before = before[: match.start()].rstrip()


def _block_kind(header: str) -> str:
    """Return whether the brace in ``header`` opens a statement or a definition body."""
    if format.constants.CONTROL_PATTERN.search(header):
        return format.constants.STATEMENT_BLOCK

    if format.constants.LAMBDA_PATTERN.search(header):
        return format.constants.STATEMENT_BLOCK

    return format.constants.DEFINITION_BLOCK


def _scan_closer(
    char: str, index: int, rest: str, cursor: format.model._Cursor
) -> None:
    """Pop a delimiter and close the statements a brace block ends."""
    if not cursor.delims:
        return

    if char == "}":
        if cursor.delims[-1] == format.constants.EXPR_BRACE:
            cursor.delims.pop()
            return

        if cursor.delims[-1] != format.constants.BLOCK_BRACE:
            return
    elif cursor.delims[-1] != format.constants.CLOSER_PARTNERS[char]:
        return

    cursor.delims.pop()

    if char != "}":
        return

    _close_statement(len(cursor.pending) - 1, index, cursor)
    cursor.pending.pop()
    kind = cursor.frames.pop() if cursor.frames else format.constants.DEFINITION_BLOCK
    opened = cursor.body_stack.pop() if cursor.body_stack else (index, False)
    cursor.blocks.pairs.append((opened[0], index, opened[1]))
    cursor.blocks.closes.setdefault(index, kind)

    if rest.lstrip().startswith(format.constants.CHAIN_KEYWORDS):
        return

    if any(d != format.constants.BLOCK_BRACE for d in cursor.delims):
        return

    _close_statement(len(cursor.pending) - 1, index, cursor, mark=True)


def _scan_separator(index: int, cursor: format.model._Cursor) -> None:
    """Close the statement a top-level semicolon ends."""
    if cursor.delims and cursor.delims[-1] != format.constants.BLOCK_BRACE:
        return

    _close_statement(len(cursor.pending) - 1, index, cursor)


def _open_statement(index: int, cursor: format.model._Cursor) -> None:
    """Start the statement of the current block depth unless one is open."""
    depth = len(cursor.pending) - 1

    if cursor.pending[depth] is None and cursor.closed_at.get(depth) != index:
        cursor.pending[depth] = index


def _close_statement(
    depth: int, index: int, cursor: format.model._Cursor, mark: bool = False
) -> None:
    """Close the statement open at ``depth`` and record its span."""
    if mark:
        cursor.closed_at[depth] = index

    start = cursor.pending[depth]

    if start is None:
        return

    cursor.units.append((start, index))
    cursor.pending[depth] = None
