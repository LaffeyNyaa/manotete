from __future__ import annotations
from re import Pattern, compile as re_compile

CLANG_FORMAT: str = "clang-format"


CMAKE_FORMAT: str = "cmake-format"


BLACK: str = "black"


NPX: str = "npx"


PRETTIER: str = "prettier"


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


CONTROL_PATTERN: Pattern[str] = re_compile(
    r"\b(if|for|while|switch|do|try|catch|else|case|default)\b"
)


LAMBDA_PATTERN: Pattern[str] = re_compile(r"\[[^\[\]]*\]\s*(\(|\{)")


DEFINITION_KEYWORDS: set[str] = {"class", "struct", "union", "enum", "namespace"}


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


CPP_MULTI_LINE_CONSTRUCTS: set[str] = {"block", "raw"}


CMAKE_BRACKET_ARGUMENT: Pattern[str] = re_compile(r"\[(=*)\[")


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
