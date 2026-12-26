import collections.abc

import format.constants
import format.model


def _blank_until(
    line: str, index: int, end: str, masked: list[str]
) -> tuple[int, bool]:
    """Blank out the text up to ``end``; report the index and whether it closed."""
    found = line.find(end, index)

    if found < 0:
        masked.append(format.constants.BLANK_LINE * (len(line) - index))
        return len(line), False

    masked.append(format.constants.BLANK_LINE * (found + len(end) - index))
    return found + len(end), True


def _blank_quoted(
    line: str, index: int, quote: str, masked: list[str]
) -> tuple[int, bool]:
    """Blank a quoted string; report the index and whether the closing quote came."""
    while index < len(line):
        char = line[index]

        if char == "\\":
            masked.append(format.constants.BLANK_LINE * min(2, len(line) - index))
            index += 2
            continue

        masked.append(format.constants.BLANK_LINE)
        index += 1

        if char == quote:
            return index, True

    return index, False


def _bracket_change(code: str) -> int:
    """Return how much the bracket nesting of one masked line changes."""
    opened = sum(code.count(char) for char in format.constants.OPENERS)
    closed = sum(code.count(char) for char in format.constants.CLOSERS)
    return opened - closed


def _format_off_zones(lines: list[str]) -> set[int]:
    """Collect the line indexes wrapped by ``clang-format off`` regions."""
    zone: set[int] = set()
    index = 0

    while index < len(lines):
        comment = lines[index].lstrip()

        if not comment.startswith(("//", "/*")):
            index += 1
            continue

        body = comment[2:].strip(" \t/*")

        if body != format.constants.FORMAT_OFF_MARKER:
            index += 1
            continue

        while index < len(lines):
            zone.add(index)
            closed = lines[index].lstrip()

            if closed.startswith(("//", "/*")):
                if closed[2:].strip(" \t/*") == format.constants.FORMAT_ON_MARKER:
                    break

            index += 1

        index += 1

    return zone


def _frozen_directives(codes: list[str]) -> tuple[set[int], set[int]]:
    """Collect the continuation lines of the directives that must stay frozen."""
    frozen: set[int] = set()
    open_ends: set[int] = set()

    for index, code in enumerate(codes):
        stripped = code.strip()

        if not stripped.startswith("#"):
            continue

        if _directive_name(stripped) not in format.constants.FROZEN_DIRECTIVES:
            continue

        last = index
        depth = 0

        while last < len(codes) - 1:
            depth += _bracket_change(codes[last])
            continues = depth > 0 or codes[last].rstrip().endswith("\\")

            if not continues:
                break

            last += 1

        if last == index:
            continue

        frozen.update(range(index + 1, last + 1))
        open_ends.update(range(index, last))

    return frozen, open_ends


def _directive_name(stripped: str) -> str:
    """Return the keyword of a preprocessor directive line."""
    return _identifier(stripped[1:].lstrip())


def _identifier(code: str) -> str:
    """Return the leading identifier of ``code``, or ``""`` when it has none."""
    stripped = code.lstrip()
    end = 0

    while end < len(stripped) and (stripped[end].isalnum() or stripped[end] in "_$"):
        end += 1

    return stripped[:end]


def _is_blank(index: int, state: format.model._FileState) -> bool:
    """Return True when the line holds nothing but spaces."""
    return not state.lines[index].strip()


def _is_code(index: int, state: format.model._FileState) -> bool:
    """Return True when the line holds code, not only a comment or spaces."""
    return bool(state.codes[index].strip())


def _is_comment_only(index: int, state: format.model._FileState) -> bool:
    """Return True when the line holds a comment and nothing else."""
    return bool(state.lines[index].strip()) and not _is_code(index, state)


def _is_doc_comment(index: int, state: format.model._FileState) -> bool:
    """Return True when the line opens a documentation comment."""
    return state.lines[index].lstrip().startswith(state.doc_prefixes)


def _leads_comment(state: format.model._FileState, index: int) -> bool:
    """Return True when ``index`` is comment text a statement span can absorb."""
    return index not in state.literal and _is_comment_only(index, state)


def _prev_non_blank(state: format.model._FileState, index: int) -> int | None:
    """Return the closest non-blank line above ``index``."""
    for cursor in range(index - 1, -1, -1):
        if not _is_blank(cursor, state):
            return cursor

    return None


def _next_non_blank(state: format.model._FileState, index: int) -> int | None:
    """Return the closest non-blank line below ``index``."""
    for cursor in range(index + 1, len(state.lines)):
        if not _is_blank(cursor, state):
            return cursor

    return None


def _opens_block(code: str) -> bool:
    """Return True when a code line ends by opening a brace block."""
    return code.rstrip().endswith("{")


def _closes_block(code: str) -> bool:
    """Return True when a code line ends the brace block it belongs to."""
    return code.strip().startswith(format.constants.TAIL_KEYWORDS)


def _is_label(code: str) -> bool:
    """Return True for ``case``/``default`` labels and access specifiers."""
    word = _identifier(code)

    if word in format.constants.LABEL_KEYWORDS:
        return True

    return word in format.constants.ACCESS_SPECIFIERS and code.strip().endswith(":")


def _is_preprocessor(code: str) -> bool:
    """Return True when a code line is a preprocessor directive."""
    return code.lstrip().startswith("#")


def _preprocessor_name(code: str) -> str:
    """Return the keyword of the directive on a preprocessor line."""
    return _directive_name(code.lstrip())


def _build_unit(
    state: format.model._FileState, start: int, end: int, definition: bool | None = None
) -> format.model._Unit:
    """Attach the leading comment group to a statement span and shape it."""
    head = start
    doc = False

    while head > 0 and _leads_comment(state, head - 1):
        head -= 1
        doc = doc or _is_doc_comment(head, state)

    return format.model._Unit(
        start=start,
        end=end,
        head=head,
        doc=doc,
        definition=(
            _is_definition(state, start, end) if definition is None else definition
        ),
    )


def _is_definition(state: format.model._FileState, start: int, end: int) -> bool:
    """Return True when the span is a class, struct, union, enum or namespace body."""
    if state.codes[start].strip().startswith("{"):
        return False

    for index in range(start, end + 1):
        word = _identifier(state.codes[index])

        if word in format.constants.DEFINITION_KEYWORDS:
            return True

        if word and word not in format.constants.DEFINITION_LEADERS:
            return False

    return False


def _block_top(
    _state: format.model._FileState, blocks: format.model._Blocks, index: int
) -> bool:
    """Return True when ``index`` opens a block whose content follows it."""
    return index in blocks.opens


def _block_tail(
    _state: format.model._FileState, blocks: format.model._Blocks, index: int
) -> bool:
    """Return True when ``index`` closes the block the content above it belongs to."""
    return index in blocks.closes


def _block_open_edge(
    _state: format.model._FileState, blocks: format.model._Blocks, index: int
) -> bool:
    """Return True when ``index`` is a control block edge that may lose a blank."""
    return blocks.opens.get(index) == format.constants.STATEMENT_BLOCK


def _block_close_edge(
    _state: format.model._FileState, blocks: format.model._Blocks, index: int
) -> bool:
    """Return True when ``index`` is a control block edge that may lose a blank."""
    return blocks.closes.get(index) == format.constants.STATEMENT_BLOCK


def _statement_gap(
    state: format.model._FileState,
    blocks: format.model._Blocks,
    rules: format.model._Rules,
    first: int,
    second: int,
) -> bool:
    """Return True when the blank between ``first`` and ``second`` tears a statement.

    A blank may only separate statements, so the pass never leaves one where a
    delimiter is still open and never adds one there either. The format's own hook
    decides the sole exception, because only it can tell a data list's row spacing
    from a torn statement.
    """
    protected = rules.row_gap(state, blocks, first, second)
    return first in blocks.expr_edges and not protected


def _plan_blank_lines(
    state: format.model._FileState,
    units: list[format.model._Unit],
    blocks: format.model._Blocks,
    rules: format.model._Rules,
) -> tuple[set[int], set[int]]:
    """Decide which lines get a blank above them and which blanks to drop."""
    inserts: set[int] = set()

    for unit in units:
        if not unit.multiline or unit.definition or _unit_locked(state, unit):
            continue

        above = _prev_non_blank(state, unit.head)
        below = _next_non_blank(state, unit.end)

        if (
            above is not None
            and not _locked_between(state, above, unit.head)
            and not rules.top(state, blocks, above)
            and not rules.list_gap(state, blocks, above, unit.head)
            and not _statement_gap(state, blocks, rules, above, unit.head)
        ):
            inserts.add(unit.head)

        if (
            below is not None
            and not _locked_between(state, unit.end, below)
            and not rules.tail(state, blocks, below)
            and not rules.top(state, blocks, unit.end)
            and not rules.list_gap(state, blocks, unit.end, below)
            and not _statement_gap(state, blocks, rules, unit.end, below)
        ):
            inserts.add(below)

    flat = rules.flat_bodies(state, units, blocks, inserts)
    return inserts, _blank_run_deletions(state, inserts, blocks, rules, flat)


def _unit_locked(state: format.model._FileState, unit: format.model._Unit) -> bool:
    """Return True when a unit reaches into a hand-written region."""
    return any(index in state.zone for index in range(unit.head, unit.end + 1))


def _locked_between(state: format.model._FileState, first: int, second: int) -> bool:
    """Return True when an insertion position touches a protected line."""
    if first in state.zone or second in state.zone:
        return True

    return second in state.frozen or first in state.open_ends


def _blank_run_deletions(
    state: format.model._FileState,
    inserts: set[int],
    blocks: format.model._Blocks,
    rules: format.model._Rules,
    flat: dict[int, int],
) -> set[int]:
    """Remove the blanks inside a statement's continuation or at a control edge.

    A body marked tight loses the blanks between its steps too, because its
    steps read as one thought; a flat record body loses every blank in its span.
    """
    deletes: set[int] = set()
    index = 0

    while index < len(state.lines):
        if not _is_blank(index, state):
            index += 1
            continue

        run_start = index

        while index < len(state.lines) and _is_blank(index, state):
            index += 1

        run = range(run_start, index)
        previous = _prev_non_blank(state, run_start)
        following = _next_non_blank(state, index - 1)

        if following in inserts or previous is None or following is None:
            continue

        protected = any(line in state.zone or line in state.frozen for line in run)

        if protected or _locked_between(state, previous, following):
            continue

        if (
            previous in blocks.continuations
            or rules.open_edge(state, blocks, previous)
            or rules.close_edge(state, blocks, following)
            or _in_tight_body(blocks, previous, following)
            or _in_flat_body(flat, previous, following)
            or rules.list_gap(state, blocks, previous, following)
        ):
            deletes.update(run)

    return deletes


def _in_tight_body(blocks: format.model._Blocks, previous: int, following: int) -> bool:
    """Return True when the blank sits inside a body that must stay tight."""
    return any(
        start < previous and following < end for start, end in blocks.tight.items()
    )


def _in_flat_body(flat: dict[int, int], previous: int, following: int) -> bool:
    """Return True when the blank sits inside a body that must stay flat."""
    return any(start <= previous and following <= end for start, end in flat.items())


def _terminal_blank(lines: list[str]) -> str:
    """Return the blank line that keeps the terminator the file already uses."""
    return (
        format.constants.CR_BLANK_LINE
        if any(line.endswith("\r") for line in lines)
        else format.constants.BLANK_LINE
    )


def _build_lines(
    lines: list[str], inserts: set[int], deletes: set[int], blank: str
) -> collections.abc.Iterator[str]:
    """Emit the file with the planned blanks inserted and removed."""
    for index, line in enumerate(lines):
        if index in deletes:
            continue

        if index in inserts and (index == 0 or lines[index - 1].strip()):
            yield blank

        yield line


def apply_blank_lines(text: str, rules: format.model._Rules) -> str:
    """Add the blank lines around multi-line statements, drop the block-edge ones."""
    state = rules.read(text)
    units, blocks = rules.units(state)
    inserts, deletes = _plan_blank_lines(state, units, blocks, rules)
    blank = _terminal_blank(state.lines)
    return "\n".join(_build_lines(state.lines, inserts, deletes, blank))
