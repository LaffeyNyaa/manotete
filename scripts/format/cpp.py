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


def _cpp_list_gap(
    state: format.model._FileState,
    blocks: format.model._Blocks,
    previous: int,
    following: int,
) -> bool:
    """Return True when the blank between two lines breaks up a braced data list.

    A braced list is a single statement, so its only legitimate seam is the blank
    an author put between two one-line rows: a gap at a list edge, next to a
    multi-line element, or inside such an element splits one statement instead.
    """
    span = _enclosing_list(blocks, previous, following)

    if span is None or _in_hosted_body(blocks, span, previous, following):
        return False

    return not _cpp_row_gap(state, blocks, previous, following)


def _cpp_row_gap(
    state: format.model._FileState,
    blocks: format.model._Blocks,
    previous: int,
    following: int,
) -> bool:
    """Return True when the blank is the row spacing an author chose in a data list.

    This is the one seam inside a statement's continuation that the format keeps, and
    every other rule defers to it. A list wrapped in a deeper list is a single element
    of that deeper one rather than a table of its own, and a body the list hosts is
    code, so neither earns the exemption.
    """
    span = _enclosing_list(blocks, previous, following)

    if span is None or _in_hosted_body(blocks, span, previous, following):
        return False

    if any(start < span[0] and span[1] < end for start, end in blocks.braces):
        return False

    return _is_list_row(state, blocks, span, previous) and _is_list_row(
        state, blocks, span, following
    )


def _enclosing_list(
    blocks: format.model._Blocks, previous: int, following: int
) -> tuple[int, int] | None:
    """Return the innermost braced list holding both sides of the blank.

    Two lists can open on one line, as in `= {{`, so the tie breaks on the span
    that closes first: that one is the deeper list.
    """

    inner = [
        span for span in blocks.braces if span[0] <= previous and following <= span[1]
    ]

    if not inner:
        return None

    return max(inner, key=lambda span: (span[0], -span[1]))


def _is_list_row(
    state: format.model._FileState,
    blocks: format.model._Blocks,
    span: tuple[int, int],
    index: int,
) -> bool:
    """Return True when ``index`` is one whole row of the list ``span``.

    A line that opens or closes a delimiter reaching another line belongs to a
    multi-line element, which the list keeps tight. A row that is only string
    literals also masks to nothing, so the written line decides those: a comment
    masks to nothing too and stays a non-row, since it belongs to the line under it
    and a blank may not sit between them.
    """
    start, end = span

    if not start < index < end or index in blocks.wraps:
        return False

    if state.codes[index].strip():
        return True

    written = state.lines[index].strip()

    return bool(written) and not written.startswith(format.constants.COMMENT_START)


def _in_hosted_body(
    blocks: format.model._Blocks, span: tuple[int, int], previous: int, following: int
) -> bool:
    """Return True when the blank sits inside a body hosted by the list ``span``.

    A lambda or scope block written into a data table is code, not a row: its own
    statements keep the ordinary spacing rules, so the list must not flatten the
    blanks between them. An enclosing function body is not such a host, because it
    opens before the list does.
    """

    return any(
        span[0] <= start < previous and following < end <= span[1]
        for start, end, _function in blocks.pairs
    )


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


def _cpp_flat_bodies(
    state: format.model._FileState,
    units: list[format.model._Unit],
    blocks: format.model._Blocks,
    inserts: set[int],
) -> dict[int, int]:
    """Return the class/struct bodies whose interior blanks must be dropped.

    Short access blocks and short struct bodies without access labels lose
    their interior blanks when their members are simple and unannotated.
    """
    flat: dict[int, int] = {}

    for open_line, close_line, header_start in _record_bodies(state, units, blocks):
        words = _header_words(state, header_start, open_line)

        if not words & format.constants.RECORD_KEYWORDS or "enum" in words:
            continue

        labels = sorted(
            unit.start
            for unit in units
            if unit.start == unit.end
            and open_line <= unit.start < close_line
            and _access_label(state.codes[unit.start])
        )

        if labels:
            _flat_access_blocks(
                state, units, inserts, open_line, close_line, labels, flat
            )
        elif (
            "struct" in words
            and _flat_code_lines(state, open_line + 1, close_line - 1)
            <= format.constants.FLAT_BODY_MAX_CODE_LINES
            and _simple_body(state, units, inserts, open_line, close_line)
        ):
            flat[open_line] = close_line

    return flat


def _record_bodies(
    state: format.model._FileState,
    units: list[format.model._Unit],
    blocks: format.model._Blocks,
) -> list[tuple[int, int, int]]:
    """Return ``(open_brace, close_brace, header_start)`` for each definition body."""
    bodies: list[tuple[int, int, int]] = []

    for open_line, close_line, _function in blocks.pairs:
        if blocks.opens.get(open_line) != format.constants.DEFINITION_BLOCK:
            continue

        heads = [
            unit.start
            for unit in units
            if unit.end == close_line and unit.start <= open_line
        ]

        if heads:
            bodies.append((open_line, close_line, min(heads)))

    return bodies


def _header_words(
    state: format.model._FileState, start: int, open_line: int
) -> set[str]:
    """Return the identifiers written in a definition header."""
    header = " ".join(state.codes[start : open_line + 1])
    words: set[str] = set()
    index = 0

    while index < len(header):
        word = format.lexer._identifier(header[index:])

        if word:
            words.add(word)
            index += len(word)
        else:
            index += 1

    return words


def _access_label(code: str) -> bool:
    """Return True for a standalone access specifier label."""
    return format.lexer._is_label(code) and (
        format.lexer._identifier(code) in format.constants.ACCESS_SPECIFIERS
    )


def _flat_access_blocks(
    state: format.model._FileState,
    units: list[format.model._Unit],
    inserts: set[int],
    open_line: int,
    close_line: int,
    labels: list[int],
    flat: dict[int, int],
) -> None:
    """Flatten the short access blocks of a record body."""
    for position, label in enumerate(labels):
        end = labels[position + 1] - 1 if position + 1 < len(labels) else close_line
        last = min(end, close_line - 1)

        short = (
            _flat_code_lines(state, label + 1, last)
            <= format.constants.FLAT_BODY_MAX_CODE_LINES
        )

        if short and _simple_body(state, units, inserts, label, end):
            flat[label] = end


def _flat_code_lines(state: format.model._FileState, first: int, last: int) -> int:
    """Count non-empty code lines in the inclusive span ``[first, last]``.

    Brace-only lines, blanks and comment-only lines are not declarations.
    """

    return sum(
        1
        for line in range(first, last + 1)
        if format.lexer._is_code(line, state)
        and state.codes[line].strip().strip("{};,")
    )


def _simple_body(
    state: format.model._FileState,
    units: list[format.model._Unit],
    inserts: set[int],
    start: int,
    end: int,
) -> bool:
    """Return True when the span holds only one-line, unannotated statements."""
    for unit in units:
        if not unit.multiline or (unit.start <= start and end <= unit.end):
            continue

        if start <= unit.start and unit.end <= end:
            return False

    return not any(start < index <= end for index in inserts)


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

    tail = cursor.delims

    if tail and tail[-1] != format.constants.BLOCK_BRACE:
        cursor.blocks.expr_edges.add(index)


def _body_tail(cursor: format.model._Cursor) -> list[str]:
    """Return the delimiters opened inside the innermost block body.

    Only those say where the current statement stands. An outer call's parenthesis
    belongs to the enclosing statement, so letting it into the decision hides a
    lambda header that clang-format wrapped over two lines and makes every later
    statement of the file look like one torn continuation.
    """
    depth = len(cursor.delims)

    while depth and cursor.delims[depth - 1] != format.constants.BLOCK_BRACE:
        depth -= 1

    return cursor.delims[depth:]


def _line_continues(code: str, cursor: format.model._Cursor) -> bool:
    """Return True when the line leaves its statement open on the next line."""
    if cursor.pending[-1] is None:
        return False

    tail = _body_tail(cursor)

    # A braced list's own blanks are row separators the author chose, not a torn
    # statement: treating them as continuations would delete every one of them
    # here, before _cpp_list_gap can tell the blanks that stay from the rest. The
    # innermost body bounds the question, because a list nested in an outer call is
    # still that list, while the call's own parentheses are a real continuation.
    if any(d in format.constants.EXPR_BRACES for d in tail):
        return False

    if any(d != format.constants.BLOCK_BRACE for d in tail):
        return True

    return code.rstrip().endswith(format.constants.CONTINUATION_TOKENS)


def _is_scope_brace(state: format.model._FileState, index: int) -> bool:
    """Return True when the line holds nothing but an opening brace."""
    return state.codes[index].strip() == "{"


def _push_delim(delim: str, index: int, cursor: format.model._Cursor) -> None:
    """Push a delimiter together with the line that opened it."""
    cursor.delims.append(delim)
    cursor.delim_lines.append(index)


def _pop_delim(index: int, cursor: format.model._Cursor) -> None:
    """Pop the innermost delimiter and record the span when it wrapped lines.

    Only expression delimiters are recorded. A block body may legitimately hold
    blanks, so its braces say nothing about how a data list is laid out.
    """
    delim = cursor.delims.pop()
    opened = cursor.delim_lines.pop()

    if delim == format.constants.BLOCK_BRACE or opened >= index:
        return

    cursor.blocks.wraps.add(opened)
    cursor.blocks.wraps.add(index)

    if delim == format.constants.LIST_BRACE:
        cursor.blocks.braces.add((opened, index))


def _scan_opener(
    state: format.model._FileState,
    char: str,
    index: int,
    position: int,
    cursor: format.model._Cursor,
) -> None:
    """Push a delimiter and, unless it opens a block, the statement it belongs to."""
    if char != "{":
        _push_delim(char, index, cursor)
        _open_statement(index, cursor)
        return

    if _is_block_brace(state, index, position, cursor):
        _push_delim(format.constants.BLOCK_BRACE, index, cursor)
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

    delim = (
        format.constants.LIST_BRACE
        if _is_list_brace(state, index, position, cursor)
        else format.constants.EXPR_BRACE
    )

    _push_delim(delim, index, cursor)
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

    A line-final brace glued to what it initialises is the exception: that shape is
    a braced value, so treating it as a body would split one data declaration into
    several scope blocks and let the body rules space its rows like statements.

    A line-final brace whose own line already ends a body header opens that body
    even while an outer call stays open: a long lambda capture list wraps, so the
    header's closing bracket and the brace can sit on a line the lambda pattern
    cannot see. Requiring the whole stack to hold nothing but block braces instead
    reads such a body as an argument list and loses every statement after it.
    The same wrap can strand a trailing qualifier after that bracket, so the
    lead-in is judged only once every qualifier token is off.
    """
    code = state.codes[index]
    raw = code[:position]
    before = raw.rstrip()

    if not code.rstrip().endswith("{"):
        return bool(format.constants.BRACE_BODY_BEFORE.search(_drop_qualifiers(before)))

    if _is_braced_list_lead(raw):
        return False

    if before and (
        format.constants.BRACE_BODY_BEFORE.search(_drop_qualifiers(before))
        or format.constants.LAMBDA_PATTERN.search(code)
    ):
        return True

    return all(d == format.constants.BLOCK_BRACE for d in _body_tail(cursor))


def _is_list_brace(
    state: format.model._FileState,
    index: int,
    position: int,
    cursor: format.model._Cursor,
) -> bool:
    """Return True when an expression brace opens a braced data list or element.

    A list lead-in names a list outright. A brace alone on its line is a row of
    whatever encloses it: a list's nested element, or the braced argument of a call
    split across lines. Any other lead-in is a name or a header, so a brace glued to
    `]` or `)` opens a lambda or control body and keeps ordinary statement spacing;
    recording only the real lists is what stops the rule from flattening a body
    nested in a call argument, where the classifier cannot see the capture list.
    """
    raw = state.codes[index][:position]
    before = raw.rstrip()

    if _is_braced_list_lead(raw):
        return True

    if before:
        return False

    enclosing = cursor.delims[-1] if cursor.delims else None

    return enclosing in format.constants.LIST_HOSTS


def _is_braced_list_lead(raw: str) -> bool:
    """Return True when the text before a line-final brace can only precede a list.

    Spacing decides it: `SpaceBeforeCpp11BracedList: false` glues a braced value to
    its lead-in, so `text_box{`, `values{` and `>{` are lists, while every body
    header ends in the space before its brace. A spaced brace still names a list
    when the lead-in is `=`, `,` or a return keyword, which is how clang-format
    writes `= {` and the braced argument of `draw(a, {`.
    """
    before = raw.rstrip()

    if not before:
        return False

    if len(before) == len(raw):
        return before[-1] not in format.constants.BRACE_BODY_GLUED

    return bool(format.constants.BRACE_LIST_BEFORE.search(before))


def _drop_qualifiers(before: str) -> str:
    """Strip every trailing ref/const/noexcept token of a function signature."""
    while True:
        match = format.constants.BRACE_QUALIFIER.search(before)

        if match is None:
            return before

        # One pass is not enough: clang-format wraps a long lambda header, so the
        # brace's own line can end on `mutable` while the delimiter naming the body
        # sits higher, and a single strip would leave that qualifier in the way.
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
        if cursor.delims[-1] in format.constants.EXPR_BRACES:
            _pop_delim(index, cursor)
            return

        if cursor.delims[-1] != format.constants.BLOCK_BRACE:
            return
    elif cursor.delims[-1] != format.constants.CLOSER_PARTNERS[char]:
        return

    _pop_delim(index, cursor)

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

    # Only the delimiters this body opened can keep the closing brace inside one
    # statement: an outer call's parenthesis is the enclosing statement's business,
    # while a parenthesis the body itself opened means its own statement is torn.
    if any(d != format.constants.BLOCK_BRACE for d in _body_tail(cursor)):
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
