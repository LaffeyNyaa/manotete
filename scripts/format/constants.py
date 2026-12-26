import re

CLANG_FORMAT: str = "clang-format"


CMAKE_FORMAT: str = "cmake-format"


BLACK: str = "black"


NPX: str = "npx"


# Pinned so a prettier release that reshapes JSON/Markdown/YAML cannot
# silently rewrite committed files; bump deliberately.
PRETTIER: str = "prettier@3.10.3"


PRETTIER_TAB_WIDTH: str = "2"


PRETTIER_END_OF_LINE: str = "lf"


CLANG_EXTENSIONS: set[str] = {
    ".h",
    ".c",
    ".cc",
    ".cpp",
    ".cxx",
}


CMAKE_FILENAMES: set[str] = {"CMakeLists.txt"}


CMAKE_EXTENSIONS: set[str] = {".cmake"}


PYTHON_EXTENSIONS: set[str] = {".py"}


SHADER_EXTENSIONS: set[str] = {".vert", ".frag", ".comp"}


PRETTIER_PARSERS: dict[str, str] = {
    ".json": "json",
    ".md": "markdown",
    ".yaml": "yaml",
    ".yml": "yaml",
}


SKIP_DIRS: set[str] = {
    "build",
    "third_party",
    # The license texts are the upstream files themselves, byte for byte, so no
    # formatter may re-indent, re-wrap or re-terminate them.
    "licenses",
    "vcpkg_installed",
    "out",
    ".git",
    ".cache",
    ".vs",
    ".idea",
    ".vscode",
    "node_modules",
    "CMakeFiles",
}


# Source paths may use a directory name that collides with a generated-output
# pattern (e.g. the scripts/build Python package). Such paths stay format-able.
SKIP_DIR_EXEMPTIONS: set[tuple[str, ...]] = {
    ("scripts", "build"),
}


BATCH_SIZE: int = 40


# Generated data blobs are kept exactly as their upstream produces them.
SKIP_FILES: set[str] = {
    "shaders_embedded.h",
}


SKIP_SUFFIXES: set[str] = {".patch", ".diff"}


# The newline stage only considers text files, and skips anything this big.
MAX_TEXT_BYTES: int = 4 * 1024 * 1024


OPENERS: str = "([{"


CLOSERS: str = ")]}"


CLOSER_PARTNERS: dict[str, str] = {")": "(", "]": "[", "}": "{"}


# Characters that continue a numeric literal run when walking left from an
# apostrophe: digits, hex/binary exponent letters, the x of 0x, and separators.
DIGIT_SEPARATOR_RUN: str = "0123456789abcdefABCDEFxX'"

# A character literal may carry one of these prefixes; a digit separator never
# follows one, so they break a would-be numeric run.
CHAR_LITERAL_PREFIXES: str = "uUL"


# A brace at a line's end at block level opens a body; a brace anywhere else
# (inside unclosed parens or mid-line) is a braced list inside one expression.
# A braced data list is marked apart because only its row gaps are the list
# rule's business: a lambda or control body hiding among expression braces
# (a call argument split over lines) must not be read as a table.
BLOCK_BRACE: str = "{"
EXPR_BRACE: str = "{E"
LIST_BRACE: str = "{L"

EXPR_BRACES: frozenset[str] = frozenset({EXPR_BRACE, LIST_BRACE})


# A line ending in one of these continues its statement on the next line, so a
# blank line may not sit after it.
CONTINUATION_TOKENS: tuple[str, ...] = (
    "&&",
    "||",
    "->",
    "::",
    "+",
    "-",
    "*",
    "/",
    "%",
    "=",
    "?",
    "&",
    "|",
    "^",
)

# Qualifier tokens that can sit between a function signature's closing paren
# and the brace of its single-line body.
BRACE_QUALIFIER: re.Pattern[str] = re.compile(
    r"(?:\b(?:const|volatile|constexpr|consteval|noexcept|mutable|override|final)\b|&&|&)$"
)

# What a mid-line brace must follow to open a body instead of a braced list.
BRACE_BODY_BEFORE: re.Pattern[str] = re.compile(r"(?:\b(?:else|try|do)\b|[)\]}])$")

# What a spaced line-final brace must follow to be a braced list instead of a body.
# A braced value is normally glued to its lead-in (see BRACE_BODY_GLUED); these are
# the spaced lead-ins clang-format still writes for a list: `= {`, `,{`, `return {`.
BRACE_LIST_BEFORE: re.Pattern[str] = re.compile(r"(?:[=,]|\b(?:return|co_return)\b)$")

# A line-final brace glued to one of these opens a body whose space was left out:
# a lambda's `[]{` or a signature's `){`. Any other character a brace touches
# names a braced value, because `SpaceBeforeCpp11BracedList: false` keeps `x{`,
# `values{` and `>{` tight while every body header keeps its space, and a braced
# argument is tight against the opening paren of the call.
BRACE_BODY_GLUED: str = ")]"

# Delimiters that host a braced value: a list holds its own elements, and an open
# call or subscript holds the braced argument written alone on its line.
LIST_HOSTS: frozenset[str] = frozenset({LIST_BRACE, "(", "["})


BLANK_LINE: str = ""


CR_BLANK_LINE: str = "\r"


# Hand-written regions are left completely alone by the blank-line pass.
FORMAT_OFF_MARKER: str = "clang-format off"


FORMAT_ON_MARKER: str = "clang-format on"


PREPROCESSOR_OPENERS: set[str] = {"if", "ifdef", "ifndef"}


PREPROCESSOR_BRANCHES: set[str] = {"else", "elif"}


PREPROCESSOR_CLOSER: str = "endif"


FROZEN_DIRECTIVES: set[str] = {"define"}


TOP_KEYWORDS: set[str] = {"else", "try", "do"}


TAIL_KEYWORDS: tuple[str, ...] = ("}", "else", "catch")


CHAIN_KEYWORDS: tuple[str, ...] = ("else", "catch", "while")


LABEL_KEYWORDS: set[str] = {"case", "default"}


ACCESS_SPECIFIERS: set[str] = {"public", "private", "protected"}


STATEMENT_BLOCK: str = "statement"


DEFINITION_BLOCK: str = "definition"


CONTROL_PATTERN: re.Pattern[str] = re.compile(
    r"\b(if|for|while|switch|do|try|catch|else|case|default)\b"
)


LAMBDA_PATTERN: re.Pattern[str] = re.compile(r"\[[^\[\]]*\]\s*(\(|\{)")


DEFINITION_KEYWORDS: set[str] = {"class", "struct", "union", "enum", "namespace"}


# Definition bodies whose access blocks or single-line members can lose blanks.
RECORD_KEYWORDS: set[str] = {"class", "struct", "union"}


# Maximum non-empty code lines in a short access block or struct body to flatten.
FLAT_BODY_MAX_CODE_LINES: int = 3


DEFINITION_LEADERS: set[str] = {
    "template",
    "constexpr",
    "consteval",
    "constinit",
    "const",
    "static",
    "inline",
    "virtual",
    "explicit",
    "friend",
    "mutable",
    "thread_local",
    "typedef",
    "extern",
    "using",
    "export",
}


CPP_DOC_PREFIXES: tuple[str, ...] = ("///", "//!", "/**")


# Written prefixes of a comment line. A comment belongs to the line under it, so it
# never stands as a row of a data list even when masking leaves nothing behind.
COMMENT_START: tuple[str, ...] = ("//", "/*", "*")


CPP_MULTI_LINE_CONSTRUCTS: set[str] = {"block", "raw"}


# A body with at most this many statements keeps no blank line between them:
# a blank inside a two- or three-step body reads as a seam that is not there.
TIGHT_BODY_MAX_STATEMENTS: int = 3


CMAKE_BRACKET_ARGUMENT: re.Pattern[str] = re.compile(r"\[(=*)\[")


CMAKE_STATEMENT_OPENERS: set[str] = {"if", "foreach", "while"}


CMAKE_STATEMENT_BRANCHES: set[str] = {"elseif", "else"}


CMAKE_STATEMENT_CLOSERS: set[str] = {"endif", "endforeach", "endwhile"}


CMAKE_DEFINITION_OPENERS: set[str] = {"function", "macro"}


CMAKE_DEFINITION_CLOSERS: set[str] = {"endfunction", "endmacro"}


CMAKE_BLOCK_OPENERS: set[str] = CMAKE_STATEMENT_OPENERS | CMAKE_DEFINITION_OPENERS


CMAKE_BLOCK_CLOSERS: set[str] = CMAKE_STATEMENT_CLOSERS | CMAKE_DEFINITION_CLOSERS


CMAKE_BLOCK_COMMANDS: set[str] = (
    CMAKE_BLOCK_OPENERS | CMAKE_BLOCK_CLOSERS | CMAKE_STATEMENT_BRANCHES
)


CMAKE_LITERAL_CONSTRUCTS: set[str] = {"quoted", "bracket"}


PYTHON_CHAIN_KEYWORDS: set[str] = {"elif", "else", "except", "finally"}


PYTHON_DEFINITION_KEYWORDS: set[str] = {"def", "class"}


PYTHON_LITERAL_CONSTRUCTS: set[str] = {"string", "docstring"}


_ADAPTIVE_THRESHOLD: int = 8


_PRETTIER_LIMIT: int = 4
