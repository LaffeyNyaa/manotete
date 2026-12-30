CPP_SUFFIXES: set[str] = {".cpp", ".hpp", ".cc", ".cxx"}


C_SUFFIXES: set[str] = {".c", ".h"}


SKIP_DIRS: set[str] = {
    "build",
    "third_party",
    "assets",
    ".trae",
    ".git",
    "vcpkg_installed",
    "out",
    "licenses",
    "node_modules",
    ".cache",
    ".vs",
    ".idea",
    ".vscode",
    "CMakeFiles",
    "generated",
    ".gradle",
    ".cxx",
    "data",
    "maps",
    "characters",
}


CJK_RANGES: tuple[tuple[int, int], ...] = (
    (0x2E80, 0x9FFF),
    (0x1100, 0x11FF),
    (0x3130, 0x318F),
    (0xAC00, 0xD7AF),
    (0xF900, 0xFAFF),
    (0xFE30, 0xFE4F),
    (0xFF00, 0xFFEF),
    (0x20000, 0x2FA1F),
)


C_STDLIB_HEADERS: set[str] = {
    "assert.h",
    "complex.h",
    "ctype.h",
    "errno.h",
    "fenv.h",
    "float.h",
    "inttypes.h",
    "iso646.h",
    "limits.h",
    "locale.h",
    "math.h",
    "setjmp.h",
    "signal.h",
    "stdarg.h",
    "stdatomic.h",
    "stdbool.h",
    "stddef.h",
    "stdint.h",
    "stdio.h",
    "stdlib.h",
    "string.h",
    "tgmath.h",
    "threads.h",
    "time.h",
    "uchar.h",
    "wchar.h",
    "wctype.h",
}


TYPE_KEYWORDS: set[str] = {"struct", "union", "enum"}


INTERNAL_NAME_PATTERN: str = r"_(?:impl|internal)(?![A-Za-z0-9])"


GENERATED_HEADER_SUFFIX: str = "_embedded.h"


PROJECT_PREFIX: str = "manotete/"


VALUE_TYPE_SUFFIX: str = "_t"


RESULT_TYPE_SUFFIX: str = "_result_t"
