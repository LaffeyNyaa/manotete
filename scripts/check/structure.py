import dataclasses

import check.constants
import check.model


@dataclasses.dataclass(frozen=True)
class _Function:
    """One top-level function definition."""

    line: int


@dataclasses.dataclass(frozen=True)
class _TypeBody:
    """One top-level struct, union or enum definition."""

    line: int
    keyword: str
    name: str = ""


@dataclasses.dataclass(frozen=True)
class _StaticVariable:
    """One top-level mutable static variable declaration."""

    line: int


@dataclasses.dataclass
class _Structure:
    """Top-level declarations found in one translation unit."""

    functions: list[_Function]
    type_bodies: list[_TypeBody]
    static_variables: list[_StaticVariable]


def analyze(tokens: list[check.model._Token]) -> _Structure:
    """Classify the top-level function, type and static declarations."""
    functions: list[_Function] = []
    type_bodies: list[_TypeBody] = []
    static_variables: list[_StaticVariable] = []
    stack: list[str] = []
    depth = 0
    start = 0

    for index, token in enumerate(tokens):
        if token.text == "{":
            if depth == 0:
                kind = _classify_brace(tokens, start, index)
                stack.append(kind)

                if kind == "function":
                    span = tokens[start:index]

                    functions.append(
                        _Function(line=span[0].line if span else token.line)
                    )
                elif kind == "type":
                    _record_type(tokens, start, index, type_bodies)
            else:
                stack.append("inner")

            depth += 1
            continue

        if token.text == "}":
            if depth > 0:
                depth -= 1
                kind = stack.pop() if stack else "inner"

                if depth == 0 and kind == "function":
                    start = index + 1
                elif depth == 0 and kind == "type" and type_bodies:
                    type_bodies[-1] = dataclasses.replace(
                        type_bodies[-1],
                        name=_type_declarator_name(tokens, index),
                    )

            continue

        if token.text == ";" and depth == 0:
            _record_declaration(tokens[start:index], static_variables)
            start = index + 1

    return _Structure(
        functions=functions,
        type_bodies=type_bodies,
        static_variables=static_variables,
    )


def _classify_brace(tokens: list[check.model._Token], start: int, index: int) -> str:
    """Return whether a top-level opening brace defines a function or a value."""
    span = tokens[start:index]

    if not span:
        return "initializer"

    if span[-1].text == ")" and not any(item.text == "=" for item in span):
        return "function"

    if any(item.text == "=" for item in span):
        return "initializer"

    if any(
        item.kind == "identifier" and item.text in check.constants.TYPE_KEYWORDS
        for item in span
    ):
        return "type"

    return "initializer"


def _record_type(
    tokens: list[check.model._Token],
    start: int,
    index: int,
    type_bodies: list[_TypeBody],
) -> None:
    """Record a top-level struct, union or enum body."""
    for item in tokens[start:index]:
        if item.kind == "identifier" and item.text in check.constants.TYPE_KEYWORDS:
            type_bodies.append(_TypeBody(line=item.line, keyword=item.text))
            return


def _type_declarator_name(tokens: list[check.model._Token], index: int) -> str:
    """Return the typedef name declared after a type body's closing brace."""
    for token in tokens[index + 1 :]:
        if token.text == ";":
            break

        if token.kind == "identifier":
            return token.text

    return ""


def _record_declaration(
    span: list[check.model._Token],
    static_variables: list[_StaticVariable],
) -> None:
    """Record one file-scope mutable static variable declaration."""
    if not span:
        return

    texts = [item.text for item in span]

    if "static" not in texts or "const" in texts:
        return

    if _is_function_declaration(span):
        return

    line = next(item.line for item in span if item.text == "static")
    static_variables.append(_StaticVariable(line=line))


def _is_function_declaration(span: list[check.model._Token]) -> bool:
    """Return True when a file-scope declaration declares a function prototype."""
    texts = [item.text for item in span]

    if "static" not in texts or "=" in texts:
        return False

    for position, item in enumerate(span):
        if item.text != "(":
            continue

        following = span[position + 1].text if position + 1 < len(span) else ""
        return following != "*"

    return False
