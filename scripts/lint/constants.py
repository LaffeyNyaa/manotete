import re

CLANG_TIDY: str = "clang-tidy"


CLANG_SCAN_DEPS: str = "clang-scan-deps"


BUILD_DIR: str = "build"


DATABASE: str = "compile_commands.json"


CACHE_DIR: str = "lint-cache"


CACHE_FILE: str = "cache.json"


SCAN_DB: str = "scan.json"


SCAN_OUT: str = "scan.lnt"


# The directories holding the project's own C++; diagnostics reported anywhere
# else (third-party, generated, system) are noise this tool must never show.
SOURCE_ROOTS: set[str] = {"apps", "engine", "game", "inference", "tests"}


SOURCE_SUFFIXES: set[str] = {".c", ".cc", ".cpp", ".cxx"}


DIAGNOSTIC_PATTERN: re.Pattern[str] = re.compile(
    r"^(.+?):(\d+):(\d+): (warning|error): (.*)$"
)


DEP_SEPARATOR_PATTERN: re.Pattern[str] = re.compile(r"(?<!\\) ")


MAX_WORKERS: int = 16


FAILURE_LINE_LIMIT: int = 160
