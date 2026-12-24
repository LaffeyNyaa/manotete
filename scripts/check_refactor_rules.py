#!/usr/bin/env python3
"""Static consistency checks for the refactor rules (standard library only).

Usage:
    python scripts/check_refactor_rules.py [--json] [--fail-on none|static|cmake|all]
                                          [--exclude GLOB...] [--show-candidates]

Must be run from the repository root. Four independent reports are produced:

1. ``file_scope_mutable_statics``: mutable ``static`` variables at file or
   namespace scope in C/C++ sources (``const`` and ``constexpr`` excluded,
   function-local and class-member statics excluded). Exact text/brace-depth
   heuristic; findings carry path and line number.
2. ``cmake``: consistency between explicit source files on disk under
   ``apps``, ``engine``, ``game``, ``inference``, ``tests`` and the literal
   source paths in ``CMakeLists.txt`` and ``tests/CMakeLists.txt``. Entries
   inside ``if()`` blocks (platform/optional branches), ``${...}`` variables
   and generated paths are excluded from hard violations; ``--exclude`` adds
   known exemptions (path prefixes or globs).
3. ``free_functions_nonconst_ref_first``: APPROXIMATE text/regex scan for
   free functions whose first parameter is a non-const reference. Counts and
   top files are for triage and must be confirmed manually or with clang
   tooling; it cannot distinguish declarations from definitions, templates,
   out-of-line namespace qualifications or indirect mutation reliably.
4. ``restatement_comment_candidates``: APPROXIMATE prefix scan for ``///``
   doc comments that may merely restate the code. Candidates only, not
   violations.

By default the script always exits 0 unless ``--fail-on`` selects a category
with findings, so it can be added to a workflow without blocking later stages.
"""

import argparse
import collections
import fnmatch
import json
import pathlib
import re
import sys

SOURCE_ROOTS: set[str] = {"apps", "engine", "game", "inference", "tests"}

SOURCE_SUFFIXES: set[str] = {".c", ".cc", ".cpp", ".cxx"}

HEADER_SUFFIXES: set[str] = {".h", ".hpp", ".hh", ".hxx"}

CMAKE_SOURCE_PATTERN: re.Pattern[str] = re.compile(
    r"(?<![\w/.-])([\w./-]+\.(?:cpp|cc|c|cxx))(?![\w.])"
)

STATIC_LINE_PATTERN: re.Pattern[str] = re.compile(r"^\s*static\b(?!\s*assert\b)")

CONST_SPECIFIER_PATTERN: re.Pattern[str] = re.compile(r"\b(?:const|constexpr)\b")

FUNCTION_LINE_PATTERN: re.Pattern[str] = re.compile(
    r"^\s*(?:template\s*<[^>]*>\s*)?[^;=(){}]*?\b([A-Za-z_]\w*)\s*\(([^();{}]*)\)"
)

FIRST_REF_PARAM_PATTERN: re.Pattern[str] = re.compile(
    r"^[^&]*&\s*(?:\[\s*\w*\s*\])?\s*[A-Za-z_]\w*\s*$"
)

CONTROL_KEYWORDS: set[str] = {
    "if",
    "for",
    "while",
    "switch",
    "catch",
    "return",
    "sizeof",
    "decltype",
    "static_assert",
    "alignas",
    "noexcept",
    "using",
    "typedef",
}

RESTATEMENT_PREFIX: re.Pattern[str] = re.compile(
    r"^\s*///\s+(?:The|Height|Width|Writes a|Draws a|Returns a|Gets the|"
    r"Sets the|Checks if|Creates a|Computes the)\b"
)

NON_RESTATEMENT_HINT: re.Pattern[str] = re.compile(
    r"\b(?:because|since|only|must|never|until|when|while|see|valid|"
    r"lifetime|thread|lock|ABI|contract|assert)\b",
    re.IGNORECASE,
)


def parse_args(argv: list[str]) -> argparse.Namespace:
    """Return the command-line view of this run."""
    parser = argparse.ArgumentParser(
        description="Check refactor rules with lightweight static scans.",
        epilog="Report mode by default; use --fail-on to make violations set exit 1.",
    )

    parser.add_argument(
        "--json",
        action="store_true",
        help="emit a single JSON object instead of concise text",
    )

    parser.add_argument(
        "--fail-on",
        choices=("none", "static", "cmake", "all"),
        default="none",
        help="exit 1 when the selected category has violations (default: none)",
    )

    parser.add_argument(
        "--exclude",
        action="append",
        nargs="+",
        default=[],
        metavar="GLOB",
        help="known exemptions as repo-relative paths, prefixes or globs",
    )

    parser.add_argument(
        "--show-candidates",
        action="store_true",
        help="include sample lines for the approximate scans",
    )

    return parser.parse_args(argv)


def source_files(root: pathlib.Path, suffixes: set[str]) -> list[pathlib.Path]:
    """Return sorted project source files under the known source roots."""
    found: list[pathlib.Path] = []

    for name in sorted(SOURCE_ROOTS):
        directory = root / name

        if not directory.is_dir():
            continue

        for path in directory.rglob("*"):
            if path.is_file() and path.suffix in suffixes:
                found.append(path)

    return sorted(found, key=lambda path: path.relative_to(root).as_posix())


def is_excluded(relative: str, patterns: list[str]) -> bool:
    """Return True when a repo-relative path matches an exemption pattern."""
    normalized = relative.replace("\\", "/")

    for pattern in patterns:
        candidate = pattern.replace("\\", "/").strip("/")

        if (
            normalized == candidate
            or normalized.startswith(f"{candidate}/")
            or fnmatch.fnmatch(normalized, candidate)
        ):
            return True

    return False


def strip_comments_and_literals(text: str) -> str:
    """Replace comments and quoted literals with spaces, preserving newlines."""
    result: list[str] = []
    index = 0
    length = len(text)

    while index < length:
        char = text[index]
        following = text[index + 1] if index + 1 < length else ""

        if char == "/" and following == "/":
            while index < length and text[index] != "\n":
                result.append(" ")
                index += 1

            continue

        if char == "/" and following == "*":
            result.append("  ")
            index += 2

            while index < length and not (
                text[index] == "*" and text[index + 1 : index + 2] == "/"
            ):
                result.append("\n" if text[index] == "\n" else " ")
                index += 1

            if index < length:
                result.append("  ")
                index += 2

            continue

        if char in ('"', "'"):
            quote = char
            result.append(" ")
            index += 1

            while index < length and text[index] != quote:
                if text[index] == "\\" and index + 1 < length:
                    result.append("  ")
                    index += 2
                    continue

                result.append("\n" if text[index] == "\n" else " ")
                index += 1

            if index < length:
                result.append(" ")
                index += 1

            continue

        result.append(char)
        index += 1

    return "".join(result)


def brace_kind(header: str) -> str:
    """Classify an opening brace's enclosing construct from its line prefix."""
    cleaned = header.strip()

    if re.search(r"\bnamespace\b", cleaned) or re.search(r'extern\s+"C\+\+"', cleaned):
        return "namespace"

    if re.search(r"\b(?:class|struct|union|enum)\b", cleaned):
        return "type"

    return "block"


def scope_at_line(stack: list[str]) -> str:
    """Return the scope kind of a line given the open brace stack."""
    if all(kind == "namespace" for kind in stack):
        return "namespace"

    if stack and stack[-1] == "type":
        return "type"

    return "block"


def scan_file_scope_statics(
    root: pathlib.Path, files: list[pathlib.Path], exclusions: list[str]
) -> list[dict]:
    """Find mutable static variables declared at file or namespace scope."""
    findings: list[dict] = []

    for path in files:
        relative = path.relative_to(root).as_posix()

        if is_excluded(relative, exclusions):
            continue

        cleaned = strip_comments_and_literals(
            path.read_text(encoding="utf-8", errors="replace")
        )

        lines = cleaned.splitlines()
        stack: list[str] = []

        for number, line in enumerate(lines, 1):
            prefix = line.split("{", 1)[0]
            scope = scope_at_line(stack)

            if scope == "namespace" and STATIC_LINE_PATTERN.match(line):
                statement = line.strip()
                cursor = number - 1

                while (
                    ";" not in statement
                    and cursor + 1 < len(lines)
                    and scope_at_line(stack) == "namespace"
                ):
                    cursor += 1
                    statement += " " + lines[cursor].strip()

                if ";" in statement and not CONST_SPECIFIER_PATTERN.search(
                    statement.split("=", 1)[0]
                ):
                    declaration = statement.split(";", 1)[0].strip()

                    # A static function prototype or definition ends with ')' or '{'.
                    if "(" not in declaration and "{" not in declaration:
                        findings.append(
                            {
                                "path": relative,
                                "line": number,
                                "declaration": " ".join(declaration.split()),
                            }
                        )

            for char in line:
                if char == "{":
                    stack.append(brace_kind(prefix))
                elif char == "}" and stack:
                    stack.pop()

    return findings


def collect_cmake_sources(root: pathlib.Path, exclusions: list[str]) -> dict:
    """Compare explicit CMake source lists with source files on disk."""
    unconditional: set[str] = set()
    branch_only: set[str] = set()
    skipped = 0

    cmake_files = [
        (root / "CMakeLists.txt", ""),
        (root / "tests" / "CMakeLists.txt", "tests/"),
    ]

    for cmake_path, prefix in cmake_files:
        if not cmake_path.is_file():
            continue

        depth = 0

        for line in cmake_path.read_text(
            encoding="utf-8", errors="replace"
        ).splitlines():
            stripped = line.strip()

            if re.match(r"^if\s*\(", stripped):
                depth += 1
                continue

            if re.match(r"^endif\s*\(", stripped):
                depth = max(0, depth - 1)
                continue

            for match in CMAKE_SOURCE_PATTERN.finditer(line):
                raw = match.group(1)

                if raw.startswith("$") or raw.startswith("/"):
                    skipped += 1
                    continue

                relative = (prefix + raw).replace("\\", "/")
                parts = relative.split("/")

                if parts[0] not in SOURCE_ROOTS or any(
                    part in ("..", "generated") for part in parts
                ):
                    skipped += 1
                    continue

                if depth == 0:
                    unconditional.add(relative)
                    branch_only.discard(relative)
                elif relative not in unconditional:
                    branch_only.add(relative)

    unconditional = {
        item for item in unconditional if not is_excluded(item, exclusions)
    }

    branch_only = {item for item in branch_only if not is_excluded(item, exclusions)}
    listed = unconditional | branch_only

    disk = {
        path.relative_to(root).as_posix()
        for path in source_files(root, SOURCE_SUFFIXES)
        if not is_excluded(path.relative_to(root).as_posix(), exclusions)
    }

    return {
        "unconditional_count": len(unconditional),
        "branch_only_count": len(branch_only),
        "listed_count": len(listed),
        "disk_count": len(disk),
        "generated_or_variable_skipped": skipped,
        "missing_from_cmake": sorted(disk - listed),
        "missing_from_disk": sorted(unconditional - disk),
        "branch_only": sorted(branch_only),
    }


def scan_nonconst_ref_free_functions(
    root: pathlib.Path,
    files: list[pathlib.Path],
    exclusions: list[str],
) -> dict:
    """Produce an approximate list of free functions with non-const ref first args."""
    hits: list[dict] = []

    for path in files:
        relative = path.relative_to(root).as_posix()

        if is_excluded(relative, exclusions):
            continue

        cleaned = strip_comments_and_literals(
            path.read_text(encoding="utf-8", errors="replace")
        )

        stack: list[str] = []

        for number, line in enumerate(cleaned.splitlines(), 1):
            prefix = line.split("{", 1)[0]
            scope = scope_at_line(stack)

            if scope == "namespace":
                match = FUNCTION_LINE_PATTERN.match(line)

                if match and match.group(1) not in CONTROL_KEYWORDS:
                    first = match.group(2).split(",", 1)[0].strip()

                    if (
                        "&" in first
                        and "const" not in first
                        and FIRST_REF_PARAM_PATTERN.match(first)
                        and "(" not in first
                        and ")" not in first
                    ):
                        hits.append(
                            {
                                "path": relative,
                                "line": number,
                                "function": match.group(1),
                                "first_param": " ".join(first.split()),
                            }
                        )

            for char in line:
                if char == "{":
                    stack.append(brace_kind(prefix))
                elif char == "}" and stack:
                    stack.pop()

    counts = collections.Counter(hit["path"] for hit in hits)

    return {
        "approximate": True,
        "count": len(hits),
        "top_files": [
            {"path": path, "count": count} for path, count in counts.most_common(10)
        ],
        "samples": hits[:10],
    }


def scan_restatement_comments(
    root: pathlib.Path,
    files: list[pathlib.Path],
    exclusions: list[str],
) -> dict:
    """Produce an approximate list of /// comments that may restate the code."""
    hits: list[dict] = []

    for path in files:
        relative = path.relative_to(root).as_posix()

        if is_excluded(relative, exclusions):
            continue

        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()

        for number, line in enumerate(lines, 1):
            text = line.strip()

            if (
                RESTATEMENT_PREFIX.match(text)
                and len(text) <= 96
                and not NON_RESTATEMENT_HINT.search(text)
                and not (
                    number < len(lines) and lines[number].strip().startswith("///")
                )
            ):
                hits.append({"path": relative, "line": number, "text": text})

    counts = collections.Counter(hit["path"] for hit in hits)

    return {
        "approximate": True,
        "count": len(hits),
        "top_files": [
            {"path": path, "count": count} for path, count in counts.most_common(10)
        ],
        "samples": hits[:10],
    }


def print_text(report: dict, show_candidates: bool) -> None:
    """Print the concise human-readable report."""
    statics = report["file_scope_mutable_statics"]
    cmake = report["cmake"]
    functions = report["free_functions_nonconst_ref_first"]
    comments = report["restatement_comment_candidates"]

    print("file-scope mutable static: " + str(len(statics)) + " finding(s)")

    for item in statics:
        print(f"  {item['path']}:{item['line']}: {item['declaration']}")

    print(
        "cmake sources: "
        f"{cmake['listed_count']} listed ({cmake['unconditional_count']} unconditional, "
        f"{cmake['branch_only_count']} branch-only), {cmake['disk_count']} on disk, "
        f"{cmake['generated_or_variable_skipped']} generated/variable entries skipped"
    )

    for label, key in (
        ("missing from cmake", "missing_from_cmake"),
        ("missing from disk", "missing_from_disk"),
    ):
        paths = cmake[key]
        print(f"  {label}: {len(paths)}")

        for item in paths:
            print(f"    {item}")

    for title, key in (
        (
            "approx free functions with non-const ref first param",
            "free_functions_nonconst_ref_first",
        ),
        ("approx /// restatement comment candidates", "restatement_comment_candidates"),
    ):
        section = report[key]
        print(f"{title}: {section['count']} (approximate, triage only)")

        for item in section["top_files"]:
            print(f"  {item['count']:>3}  {item['path']}")

        if show_candidates:
            for item in section["samples"]:
                detail = item.get("function") or item.get("text", "")
                extra = f" ({item['first_param']})" if "first_param" in item else ""
                print(f"    {item['path']}:{item['line']}: {detail}{extra}")


def main(argv: list[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)
    root = pathlib.Path.cwd()

    if not (root / "CMakeLists.txt").is_file():
        sys.stderr.write("error: CMakeLists.txt not found in the current directory.\n")
        sys.stderr.write("       Run this script from the repository root.\n")
        return 1

    exclusions = [item for group in args.exclude for item in group]
    code_files = source_files(root, SOURCE_SUFFIXES | HEADER_SUFFIXES)

    report = {
        "file_scope_mutable_statics": scan_file_scope_statics(
            root, source_files(root, SOURCE_SUFFIXES), exclusions
        ),
        "cmake": collect_cmake_sources(root, exclusions),
        "free_functions_nonconst_ref_first": scan_nonconst_ref_free_functions(
            root, code_files, exclusions
        ),
        "restatement_comment_candidates": scan_restatement_comments(
            root, code_files, exclusions
        ),
    }

    if args.json:
        print(json.dumps(report, indent=2, ensure_ascii=False))
    else:
        print_text(report, args.show_candidates)

    static_violations = bool(report["file_scope_mutable_statics"])

    cmake_violations = bool(
        report["cmake"]["missing_from_cmake"] or report["cmake"]["missing_from_disk"]
    )

    if args.fail_on == "static":
        return 1 if static_violations else 0

    if args.fail_on == "cmake":
        return 1 if cmake_violations else 0

    if args.fail_on == "all":
        return 1 if (static_violations or cmake_violations) else 0

    return 0


if __name__ == "__main__":
    exit(main())
