from __future__ import annotations

from format.constants import (
    BLANK_LINE,
    CHAIN_KEYWORDS,
    CLOSER_PARTNERS,
    CLOSERS,
    CONTROL_PATTERN,
    CPP_DOC_PREFIXES,
    CPP_MULTI_LINE_CONSTRUCTS,
    DEFINITION_BLOCK,
    LAMBDA_PATTERN,
    OPENERS,
    PREPROCESSOR_BRANCHES,
    PREPROCESSOR_CLOSER,
    PREPROCESSOR_OPENERS,
    STATEMENT_BLOCK,
    TOP_KEYWORDS,
)

from format.lexer import (
    _blank_quoted,
    _blank_until,
    _build_unit,
    _closes_block,
    _frozen_directives,
    _format_off_zones,
    _is_code,
    _is_label,
    _is_preprocessor,
    _opens_block,
    _preprocessor_name,
)

from format.model import _Blocks, _Cursor, _FileState, _Masked, _Unit


def _read_cpp(text: str) -> _FileState:
    """Split C/C++ ``text`` into lines and record every lexical fact the pass needs."""
    lines = text.split("\n")
    masked = _mask_code_lines(lines)
    directives = _frozen_directives(masked.codes)

    return _FileState(
        lines=lines,
        codes=masked.codes,
        zone=_format_off_zones(lines),
        frozen=masked.frozen | directives[0],
        open_ends=masked.open_ends | directives[1],
        doc_prefixes=CPP_DOC_PREFIXES,
        literal=masked.literal,
    )


def _mask_code_lines(lines: list[str]) -> _Masked:
    """Blank out comments and literals so only code characters survive."""
    codes: list[str] = []
    frozen: set[int] = set()
    open_ends: set[int] = set()
    literal: set[int] = set()
    state = "code"
    closer = ""

    for index, line in enumerate(lines):
        started_in = state
        interior = started_in in CPP_MULTI_LINE_CONSTRUCTS

        if state in {"string", "char"}:
            state = "code"

        masked: list[str] = []
        position = 0

        while position < len(line):
            if state == "code":
                state, position, closer = _enter_construct(line, position, masked)
            elif state == "block":
                position, closed = _blank_until(line, position, "*/", masked)

                if closed:
                    state = "code"
            elif state == "raw":
                position, closed = _blank_until(line, position, closer, masked)

                if closed:
                    state = "code"
            else:
                quote = '"' if state == "string" else "'"
                position, _closed = _blank_quoted(line, position, quote, masked)
                state = "code"

        if interior:
            frozen.add(index)

            if started_in == "raw":
                literal.add(index)

        if state in CPP_MULTI_LINE_CONSTRUCTS:
            open_ends.add(index)

        codes.append("".join(masked))

    return _Masked(codes=codes, frozen=frozen, open_ends=open_ends, literal=literal)


def _enter_construct(line: str, index: int, masked: list[str]) -> tuple[str, int, str]:
    """Enter the construct starting at ``index`` and report the new state."""
    tail = line[index:]

    if tail.startswith("//"):
        masked.append(BLANK_LINE * len(tail))
        return "code", len(line), ""

    if tail.startswith("/*"):
        masked.append(BLANK_LINE * 2)
        return "block", index + 2, ""

    if tail.startswith('"') and line[index - 1 : index] == "R":
        opened = tail.find("(")

        if opened > 0 and _is_raw_delimiter(tail[1:opened]):
            masked.append(BLANK_LINE * (opened + 1))
            return "raw", index + opened + 1, f'){tail[1:opened]}"'

    char = line[index]

    if char == '"':
        masked.append(BLANK_LINE)
        return "string", index + 1, ""

    if char == "'":
        masked.append(BLANK_LINE)
        return "char", index + 1, ""

    masked.append(char)
    return "code", index + 1, ""


def _is_raw_delimiter(delimiter: str) -> bool:
    """Return True when the raw string delimiter is a plain identifier."""
    return all(char.isalnum() or char == "_" for char in delimiter)


def _cpp_top(state: _FileState, _blocks: _Blocks, index: int) -> bool:
    """Return True when the C++ unit right below ``index`` sits at a block top."""
    code = state.codes[index]

    if _opens_block(code) or _is_label(code):
        return True

    if _is_preprocessor(code):
        return _preprocessor_name(code) in PREPROCESSOR_OPENERS | PREPROCESSOR_BRANCHES

    return code.strip() in TOP_KEYWORDS


def _cpp_tail(state: _FileState, _blocks: _Blocks, index: int) -> bool:
    """Return True when the C++ unit right above ``index`` sits at a block tail."""
    code = state.codes[index]

    if _closes_block(code) or _is_label(code):
        return True

    if not _is_preprocessor(code):
        return False

    name = _preprocessor_name(code)
    return name in PREPROCESSOR_OPENERS | PREPROCESSOR_BRANCHES | {PREPROCESSOR_CLOSER}


def _cpp_open_edge(state: _FileState, blocks: _Blocks, index: int) -> bool:
    """Return True when ``index`` is a control brace that opens a C++ block."""
    control = blocks.opens.get(index) == STATEMENT_BLOCK
    return _opens_block(state.codes[index]) and control


def _cpp_close_edge(state: _FileState, blocks: _Blocks, index: int) -> bool:
    """Return True when ``index`` is a control brace that closes a C++ block."""
    control = blocks.closes.get(index) == STATEMENT_BLOCK
    return _closes_block(state.codes[index]) and control


def _scan_cpp_units(state: _FileState) -> tuple[list[_Unit], _Blocks]:
    """Find every statement span, nesting through blocks with a delimiter stack."""
    cursor = _Cursor()

    for index, code in enumerate(state.codes):
        if not _is_code(index, state):
            continue

        if _is_preprocessor(code):
            _scan_preprocessor(code, index, cursor)
        else:
            _scan_code_line(state, code, index, cursor)

    for start in cursor.regions:
        cursor.units.append((start, len(state.codes) - 1))

    units = [_build_unit(state, start, end) for start, end in cursor.units]
    return units, cursor.blocks


def _scan_preprocessor(code: str, index: int, cursor: _Cursor) -> None:
    """Keep directives out of the statement stream but track ``#if`` regions."""
    cursor.pending[-1] = None
    name = _preprocessor_name(code)

    if name in PREPROCESSOR_OPENERS:
        cursor.regions.append(index)
    elif name == PREPROCESSOR_CLOSER and cursor.regions:
        cursor.units.append((cursor.regions.pop(), index))


def _scan_code_line(state: _FileState, code: str, index: int, cursor: _Cursor) -> None:
    """Feed one code line to the delimiter stack and close the units it ends."""
    for position, char in enumerate(code):
        if char in OPENERS:
            _scan_opener(state, char, index, cursor)
        elif char in CLOSERS:
            _scan_closer(char, index, code[position + 1 :], cursor)
        elif char == ";":
            _scan_separator(index, cursor)
        elif not char.isspace():
            _open_statement(index, cursor)

    if _is_label(code):
        _close_statement(len(cursor.pending) - 1, index, cursor)


def _is_scope_brace(state: _FileState, index: int) -> bool:
    """Return True when the line holds nothing but an opening brace."""
    return state.codes[index].strip() == "{"


def _scan_opener(state: _FileState, char: str, index: int, cursor: _Cursor) -> None:
    """Push a delimiter and, unless it opens a block, the statement it belongs to."""
    cursor.delims.append(char)

    if char != "{":
        _open_statement(index, cursor)
        return

    scope = cursor.pending[-1] is None and _is_scope_brace(state, index)

    if scope:
        _open_statement(index, cursor)

    head = cursor.pending[-1]
    start = index if head is None else head

    kind = (
        STATEMENT_BLOCK
        if scope
        else _block_kind(" ".join(state.codes[start : index + 1]))
    )

    cursor.frames.append(kind)
    cursor.blocks.opens[index] = kind
    cursor.pending.append(None)


def _block_kind(header: str) -> str:
    """Return whether the brace in ``header`` opens a statement or a definition body."""
    if CONTROL_PATTERN.search(header):
        return STATEMENT_BLOCK

    if LAMBDA_PATTERN.search(header):
        return STATEMENT_BLOCK

    return DEFINITION_BLOCK


def _scan_closer(char: str, index: int, rest: str, cursor: _Cursor) -> None:
    """Pop a delimiter and close the statements a brace block ends."""
    if not cursor.delims or cursor.delims[-1] != CLOSER_PARTNERS[char]:
        return

    cursor.delims.pop()

    if char != "}":
        return

    _close_statement(len(cursor.pending) - 1, index, cursor)
    cursor.pending.pop()
    kind = cursor.frames.pop() if cursor.frames else DEFINITION_BLOCK
    cursor.blocks.closes.setdefault(index, kind)

    if rest.lstrip().startswith(CHAIN_KEYWORDS):
        return

    _close_statement(len(cursor.pending) - 1, index, cursor, mark=True)


def _scan_separator(index: int, cursor: _Cursor) -> None:
    """Close the statement a top-level semicolon ends."""
    if cursor.delims and cursor.delims[-1] != "{":
        return

    _close_statement(len(cursor.pending) - 1, index, cursor)


def _open_statement(index: int, cursor: _Cursor) -> None:
    """Start the statement of the current block depth unless one is open."""
    depth = len(cursor.pending) - 1

    if cursor.pending[depth] is None and cursor.closed_at.get(depth) != index:
        cursor.pending[depth] = index


def _close_statement(
    depth: int, index: int, cursor: _Cursor, mark: bool = False
) -> None:
    """Close the statement open at ``depth`` and record its span."""
    if mark:
        cursor.closed_at[depth] = index

    start = cursor.pending[depth]

    if start is None:
        return

    cursor.units.append((start, index))
    cursor.pending[depth] = None
