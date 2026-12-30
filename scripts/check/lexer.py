import bisect
import re

import check.model

_TOKEN_PATTERN = re.compile(
    r"""
    (?P<block>/\*[\s\S]*?(?:\*/|\Z))
  | (?P<line>//[^\n]*)
  | (?P<string>(?:u8|u|U|L)?"(?:\\.|[^"\\\n])*")
  | (?P<char>(?:u8|u|U|L)?'(?:\\.|[^'\\\n])*')
  | (?P<number>(?:[0-9]|\.(?=[0-9]))(?:[eEpP][+-]|[0-9A-Za-z_.])*)
  | (?P<identifier>[A-Za-z_][A-Za-z0-9_]*)
  | (?P<space>\s+)
  | (?P<punct>::|[^\s])
    """,
    re.VERBOSE,
)


_DIRECTIVE_NAME = re.compile(r"#\s*([A-Za-z_][A-Za-z0-9_]*)?")


_INCLUDE_ARGUMENT = re.compile(r'^(?:"([^"]+)"|<([^>]+)>)')


def scan(
    text: str,
) -> tuple[
    list[str],
    list[check.model._Token],
    list[check.model._Comment],
    list[check.model._Directive],
    list[check.model._Include],
]:
    """Lex one C source into lines, code tokens, comments and directives."""
    lines = [line.rstrip("\r") for line in text.split("\n")]
    line_starts = [0]

    for index, char in enumerate(text):
        if char == "\n":
            line_starts.append(index + 1)

    comments: list[check.model._Comment] = []
    raw_tokens: list[check.model._Token] = []

    for match in _TOKEN_PATTERN.finditer(text):
        kind = match.lastgroup or ""

        if kind == "space":
            continue

        line = bisect.bisect_right(line_starts, match.start())

        if kind in {"block", "line"}:
            raw = match.group()

            comments.append(
                check.model._Comment(
                    kind=kind,
                    text=raw,
                    line=line,
                    doc=_is_doc_comment(kind, raw),
                    start=match.start(),
                    end=match.end(),
                )
            )

            continue

        raw_tokens.append(
            check.model._Token(
                kind=kind,
                text=match.group(),
                line=line,
            )
        )

    tokens, directives, includes = _split_directives(
        text, lines, line_starts, raw_tokens, comments
    )

    return lines, tokens, comments, directives, includes


def _is_doc_comment(kind: str, raw: str) -> bool:
    """Return True when a comment is a Doxygen documentation comment."""
    if kind == "line":
        return raw.startswith(("///", "//!"))

    return raw != "/**/" and raw.startswith(("/**", "/*!"))


def _split_directives(
    text: str,
    lines: list[str],
    line_starts: list[int],
    raw_tokens: list[check.model._Token],
    comments: list[check.model._Comment],
) -> tuple[
    list[check.model._Token],
    list[check.model._Directive],
    list[check.model._Include],
]:
    """Remove preprocessor tokens from the code stream and parse directives."""
    tokens: list[check.model._Token] = []
    directives: list[check.model._Directive] = []
    includes: list[check.model._Include] = []
    comment_starts = [comment.start for comment in comments]
    index = 0
    previous_line = 0

    while index < len(raw_tokens):
        token = raw_tokens[index]

        if token.text == "#" and token.line != previous_line:
            end_line = _directive_end_line(lines, token.line)
            next_index = index + 1

            while (
                next_index < len(raw_tokens) and raw_tokens[next_index].line <= end_line
            ):
                next_index += 1

            directive_text = _directive_text(
                text,
                line_starts,
                comments,
                comment_starts,
                token.line,
                end_line,
            )

            directive = _parse_directive(
                token.line,
                directive_text,
                lines[token.line - 1] if token.line <= len(lines) else "",
            )

            if directive is not None:
                directives.append(directive)

                include = _parse_include(directive)

                if include is not None:
                    includes.append(include)

            previous_line = raw_tokens[next_index - 1].line
            index = next_index
            continue

        tokens.append(token)
        previous_line = token.line
        index += 1

    return tokens, directives, includes


def _directive_end_line(lines: list[str], start_line: int) -> int:
    """Return the last physical line of a backslash-continued directive."""
    end_line = start_line

    while end_line < len(lines) and lines[end_line - 1].endswith("\\"):
        end_line += 1

    return end_line


def _directive_text(
    text: str,
    line_starts: list[int],
    comments: list[check.model._Comment],
    comment_starts: list[int],
    start_line: int,
    end_line: int,
) -> str:
    """Return a directive's raw text with comments blanked and lines joined."""
    start = line_starts[start_line - 1]
    end = line_starts[end_line] if end_line < len(line_starts) else len(text)
    chars = list(text[start:end])
    cursor = bisect.bisect_right(comment_starts, start) - 1

    if cursor < 0 or comments[cursor].end <= start:
        cursor += 1

    while cursor < len(comments) and comments[cursor].start < end:
        comment = comments[cursor]
        left = max(comment.start, start) - start
        right = min(comment.end, end) - start

        for position in range(left, right):
            if chars[position] != "\n":
                chars[position] = " "

        cursor += 1

    joined = "".join(chars)
    return re.sub(r"\\\r?\n", " ", joined).replace("\r", "")


def _parse_directive(
    line: int,
    text: str,
    raw_line: str,
) -> check.model._Directive | None:
    """Parse one comment-free directive text into its keyword and arguments."""
    match = _DIRECTIVE_NAME.match(text.lstrip())

    if match is None or match.group(1) is None:
        return None

    name = match.group(1)
    arguments = text.lstrip()[match.end() :].strip()

    return check.model._Directive(
        name=name,
        line=line,
        arguments=arguments,
        raw_line=raw_line,
    )


def _parse_include(directive: check.model._Directive) -> check.model._Include | None:
    """Parse the target of an ``#include`` directive."""
    if directive.name != "include":
        return None

    match = _INCLUDE_ARGUMENT.match(directive.arguments)

    if match is None:
        return None

    if match.group(1) is not None:
        return check.model._Include(directive.line, match.group(1), False)

    return check.model._Include(directive.line, match.group(2), True)
