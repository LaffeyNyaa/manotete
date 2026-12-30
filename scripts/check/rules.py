import pathlib
import posixpath
import re

import check.constants
import check.model
import check.structure

_INTERNAL_NAME = re.compile(check.constants.INTERNAL_NAME_PATTERN)
_IDENTIFIER = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")


def evaluate(
    source: check.model._Source, context: check.model._Context
) -> list[check.model._Violation]:
    """Run every rule against one parsed source file."""
    violations: list[check.model._Violation] = []

    violations += _check_header_in_src(source)
    violations += _check_pragma_once(source)
    violations += _check_header_guard(source)
    violations += _check_internal_name(source)
    violations += _check_doxygen_in_source(source)
    violations += _check_comment_language(source)
    violations += _check_numeric_suffix(source)
    violations += _check_cpp_residue(source)
    violations += _check_includes(source, context)
    violations += _check_structure(source)
    return violations


def _violation(
    source: check.model._Source,
    line: int,
    rule: str,
    message: str,
) -> check.model._Violation:
    return check.model._Violation(source.path, line, rule, message)


def _check_header_in_src(
    source: check.model._Source,
) -> list[check.model._Violation]:
    parts = source.path.split("/")

    if source.is_header and "src" in parts[:-1]:
        return [
            _violation(
                source,
                1,
                "header-in-src",
                "headers must live under include/, not src/",
            )
        ]

    return []


def _check_pragma_once(source: check.model._Source) -> list[check.model._Violation]:
    violations: list[check.model._Violation] = []

    for directive in source.directives:
        if directive.name != "pragma":
            continue

        if re.match(r"once(?:\s|$)", directive.arguments):
            violations.append(
                _violation(
                    source,
                    directive.line,
                    "pragma-once",
                    "#pragma once is forbidden; use an include guard",
                )
            )

    return violations


def _check_header_guard(source: check.model._Source) -> list[check.model._Violation]:
    if not source.is_header:
        return []

    expected = _expected_guard(source.path)
    violations: list[check.model._Violation] = []

    ifndef = next((item for item in source.directives if item.name == "ifndef"), None)

    if ifndef is None:
        violations.append(
            _violation(
                source,
                1,
                "header-guard",
                f"missing #ifndef header guard; expected '{expected}'",
            )
        )

        return violations

    guard = _leading_identifier(ifndef.arguments)
    first = source.directives[0]

    if first is not ifndef:
        violations.append(
            _violation(
                source,
                first.line,
                "header-guard",
                "the #ifndef header guard must be the first directive",
            )
        )

    if guard is None or guard != expected:
        violations.append(
            _violation(
                source,
                ifndef.line,
                "header-guard",
                f"header guard '{guard or ''}' must be '{expected}'",
            )
        )

    index = source.directives.index(ifndef)

    define = (
        source.directives[index + 1] if index + 1 < len(source.directives) else None
    )

    defined = _leading_identifier(define.arguments) if define else None

    if define is None or define.name != "define" or defined != guard:
        line = define.line if define else ifndef.line

        violations.append(
            _violation(
                source,
                line,
                "header-guard",
                f"#define '{guard or expected}' must immediately follow #ifndef",
            )
        )

    endif = next(
        (item for item in reversed(source.directives) if item.name == "endif"), None
    )

    if endif is None:
        violations.append(
            _violation(
                source,
                max(1, len(source.lines)),
                "header-guard",
                f"missing closing #endif // {guard or expected}",
            )
        )

        return violations

    comment = re.search(r"//\s*(\S+)", endif.raw_line)
    trailing = comment.group(1) if comment else ""

    if trailing != (guard or expected):
        violations.append(
            _violation(
                source,
                endif.line,
                "header-guard",
                f"closing #endif must end with // {guard or expected}",
            )
        )

    return violations


def _expected_guard(path: str) -> str:
    """Return the guard name derived from a header's include path."""
    parts = path.split("/")

    if "manotete" in parts:
        tail = parts[parts.index("manotete") + 1 :]
    elif "include" in parts:
        tail = parts[parts.index("include") + 1 :]
    elif "src" in parts:
        tail = [parts[0], *parts[parts.index("src") + 1 :]]
    else:
        tail = parts

    normalized = re.sub(r"[^A-Za-z0-9]", "_", "/".join(tail)).upper()
    return f"MANO_{normalized}"


def _leading_identifier(text: str) -> str | None:
    match = _IDENTIFIER.match(text.strip())
    return match.group() if match else None


def _check_internal_name(
    source: check.model._Source,
) -> list[check.model._Violation]:
    violations: list[check.model._Violation] = []
    stem = pathlib.PurePosixPath(source.path).stem

    if _INTERNAL_NAME.search(stem):
        violations.append(
            _violation(
                source,
                1,
                "internal-name",
                f"file name '{stem}' contains a forbidden _impl/_internal marker",
            )
        )

    for token in source.tokens:
        if token.kind != "identifier":
            continue

        if _INTERNAL_NAME.search(token.text):
            violations.append(
                _violation(
                    source,
                    token.line,
                    "internal-name",
                    f"identifier '{token.text}' contains a forbidden _impl/_internal marker",
                )
            )

    return violations


def _check_doxygen_in_source(
    source: check.model._Source,
) -> list[check.model._Violation]:
    if source.is_header:
        return []

    return [
        _violation(
            source,
            comment.line,
            "doxygen-in-source",
            "documentation comment is only allowed in headers",
        )
        for comment in source.comments
        if comment.doc
    ]


def _check_comment_language(
    source: check.model._Source,
) -> list[check.model._Violation]:
    violations: list[check.model._Violation] = []

    for comment in source.comments:
        for offset, line in enumerate(comment.text.split("\n")):
            if any(_is_cjk(char) for char in line):
                violations.append(
                    _violation(
                        source,
                        comment.line + offset,
                        "comment-language",
                        "comments must be written in English",
                    )
                )

    return violations


def _is_cjk(char: str) -> bool:
    code = ord(char)

    return any(start <= code <= end for start, end in check.constants.CJK_RANGES)


def _check_numeric_suffix(
    source: check.model._Source,
) -> list[check.model._Violation]:
    violations: list[check.model._Violation] = []

    for token in source.tokens:
        if token.kind != "number":
            continue

        suffix = _numeric_suffix(token.text)

        if any(char in "ufl" for char in suffix):
            violations.append(
                _violation(
                    source,
                    token.line,
                    "numeric-suffix",
                    f"numeric literal '{token.text}' must use an uppercase suffix",
                )
            )

    return violations


def _numeric_suffix(text: str) -> str:
    """Return the type suffix of a C numeric literal."""
    lower = text.lower()

    if lower.startswith("0x"):
        exponent = lower.find("p", 2)

        if exponent >= 0:
            position = exponent + 1

            if position < len(text) and text[position] in "+-":
                position += 1

            while position < len(text) and text[position] in "0123456789":
                position += 1

            return text[position:]

        position = len(text)

        while position > 2 and text[position - 1] in "uUlL":
            position -= 1

        return text[position:]

    if lower.startswith("0b"):
        position = len(text)

        while position > 2 and text[position - 1] in "uUlL":
            position -= 1

        return text[position:]

    if "." in text or "e" in lower:
        position = 0

        while position < len(text) and (
            text[position].isdigit() or text[position] == "."
        ):
            position += 1

        if position < len(text) and text[position] in "eE":
            position += 1

            if position < len(text) and text[position] in "+-":
                position += 1

            while position < len(text) and text[position].isdigit():
                position += 1

        return text[position:]

    position = len(text)

    while position > 0 and text[position - 1] in "uUlL":
        position -= 1

    return text[position:]


def _check_cpp_residue(source: check.model._Source) -> list[check.model._Violation]:
    violations: list[check.model._Violation] = []
    tokens = source.tokens

    for index, token in enumerate(tokens):
        if token.kind != "identifier":
            continue

        following = tokens[index + 1] if index + 1 < len(tokens) else None

        if token.text in {"nullptr", "namespace", "class"}:
            violations.append(
                _violation(
                    source,
                    token.line,
                    "cpp-residue",
                    f"C++ keyword '{token.text}' is not allowed",
                )
            )

            continue

        if token.text == "std" and following is not None and following.text == "::":
            violations.append(
                _violation(source, token.line, "cpp-residue", "'std::' is not allowed")
            )

            continue

        if token.text == "template" and following is not None and following.text == "<":
            violations.append(
                _violation(
                    source, token.line, "cpp-residue", "'template<' is not allowed"
                )
            )

            continue

        if (
            token.text == "extern"
            and following is not None
            and following.kind == "string"
            and following.text == '"C"'
        ):
            violations.append(
                _violation(
                    source,
                    token.line,
                    "cpp-residue",
                    'extern "C" linkage is not allowed',
                )
            )

    return violations


def _check_includes(
    source: check.model._Source, context: check.model._Context
) -> list[check.model._Violation]:
    violations: list[check.model._Violation] = []
    violations += _check_project_include_path(source, context)

    if not source.is_header:
        violations += _check_include_order(source, context)

    return violations


def _check_project_include_path(
    source: check.model._Source, context: check.model._Context
) -> list[check.model._Violation]:
    violations: list[check.model._Violation] = []

    for include in source.includes:
        if include.name.startswith(check.constants.PROJECT_PREFIX):
            if include.angle:
                violations.append(
                    _violation(
                        source,
                        include.line,
                        "project-include-path",
                        f"project header '{include.name}' must be included as \"{include.name}\"",
                    )
                )

            continue

        if include.angle or _is_generated_header(include.name):
            continue

        resolved = _resolve_relative(source.path, include.name)

        if resolved in context.headers:
            violations.append(
                _violation(
                    source,
                    include.line,
                    "project-include-path",
                    f"include '{include.name}' as \"manotete/...\" instead of a relative path",
                )
            )

    return violations


def _check_include_order(
    source: check.model._Source, context: check.model._Context
) -> list[check.model._Violation]:
    if not source.includes:
        return []

    violations: list[check.model._Violation] = []
    module = source.path.split("/")[0]
    stem = pathlib.PurePosixPath(source.path).stem
    own = _own_include(source.includes, stem)
    highest = -1

    for index, include in enumerate(source.includes):
        if (
            not include.angle
            and not include.name.startswith(check.constants.PROJECT_PREFIX)
            and not _is_generated_header(include.name)
            and _resolve_relative(source.path, include.name) not in context.headers
        ):
            violations.append(
                _violation(
                    source,
                    include.line,
                    "include-order",
                    f"header '{include.name}' must be included with angle brackets",
                )
            )

        category = _include_category(include, module, own)

        if include is own:
            if index != 0:
                violations.append(
                    _violation(
                        source,
                        include.line,
                        "include-order",
                        "the source's corresponding header must be the first include",
                    )
                )
        elif category < highest:
            violations.append(
                _violation(
                    source,
                    include.line,
                    "include-order",
                    f"include '{include.name}' is out of order",
                )
            )

        highest = max(highest, category)

    return violations


def _own_include(
    includes: list[check.model._Include], stem: str
) -> check.model._Include | None:
    project = [
        include
        for include in includes
        if not include.angle and include.name.startswith(check.constants.PROJECT_PREFIX)
    ]

    exact = [
        include
        for include in project
        if pathlib.PurePosixPath(include.name).stem == stem
    ]

    return exact[0] if exact else None


def _include_category(
    include: check.model._Include,
    module: str,
    own: check.model._Include | None,
) -> int:
    if include is own:
        return 0

    if include.angle:
        if include.name in check.constants.C_STDLIB_HEADERS:
            return 1

        if include.name.startswith(check.constants.PROJECT_PREFIX):
            return _project_category(include.name, module)

        return 2

    if include.name.startswith(check.constants.PROJECT_PREFIX):
        return _project_category(include.name, module)

    return 4


def _project_category(name: str, module: str) -> int:
    parts = name.split("/")
    included_module = parts[1] if len(parts) > 1 else ""

    return 4 if included_module == module else 3


def _is_generated_header(name: str) -> bool:
    return name.endswith(check.constants.GENERATED_HEADER_SUFFIX)


def _resolve_relative(source_path: str, name: str) -> str:
    return posixpath.normpath(posixpath.join(posixpath.dirname(source_path), name))


def _allowed_type_indices(bodies: list[check.structure._TypeBody]) -> set[int]:
    """Return the type bodies a header may keep: one type and its paired result."""
    values = [
        index
        for index, body in enumerate(bodies)
        if not body.name.endswith(check.constants.RESULT_TYPE_SUFFIX)
    ]

    if not values:
        return {0}

    allowed = {values[0]}
    value_name = bodies[values[0]].name

    if value_name.endswith(check.constants.VALUE_TYPE_SUFFIX):
        stem = value_name[: -len(check.constants.VALUE_TYPE_SUFFIX)]

        for index, body in enumerate(bodies):
            if body.name == stem + check.constants.RESULT_TYPE_SUFFIX:
                allowed.add(index)

    return allowed


def _check_structure(source: check.model._Source) -> list[check.model._Violation]:
    structure = check.structure.analyze(source.tokens)
    violations: list[check.model._Violation] = []

    if source.is_header:
        for function in structure.functions:
            violations.append(
                _violation(
                    source,
                    function.line,
                    "header-definition",
                    "function definitions (including static inline) belong in a .c file",
                )
            )

        is_types = source.path.endswith("_types.h")

        if not is_types and len(structure.type_bodies) > 1:
            allowed = _allowed_type_indices(structure.type_bodies)

            for index, body in enumerate(structure.type_bodies):
                if index in allowed:
                    continue

                violations.append(
                    _violation(
                        source,
                        body.line,
                        "single-struct-header",
                        "a header may define at most one struct/enum type, plus the result type paired with it; use a *_types.h header for shared PODs",
                    )
                )
    else:
        for variable in structure.static_variables:
            violations.append(
                _violation(
                    source,
                    variable.line,
                    "mutable-file-static",
                    "mutable file-scope static variable; use const or state owned by an object",
                )
            )

    return violations
