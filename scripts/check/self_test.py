import pathlib
import tempfile

import check.pipeline

HEADER_PATH = "engine/include/manotete/engine/core/sample.h"
SOURCE_PATH = "engine/src/core/sample.c"

BASE_HEADER = """\
#ifndef MANO_ENGINE_CORE_SAMPLE_H
#define MANO_ENGINE_CORE_SAMPLE_H

#include <stddef.h>

/// A value that carries a target.
typedef struct mano_sample {
    int target;
} mano_sample_t;

/// Returns the target.
int mano_sample_target(const mano_sample_t *sample);

#endif // MANO_ENGINE_CORE_SAMPLE_H
"""

BASE_SOURCE = """\
#include "manotete/engine/core/sample.h"

#include <stddef.h>

// A lowercase suffix such as 10u inside a comment is ignored.
static const int sample_values[] = {1, 2, 3};
static const char *const sample_label = "1.5f";

int mano_sample_target(const mano_sample_t *sample) {
    return sample == NULL ? 0 : (int)sample->target + sample_values[0] + 10U
        + (sample_label != NULL);
}
"""

TYPES_HEADER = """\
#ifndef MANO_ENGINE_CORE_SAMPLE_TYPES_H
#define MANO_ENGINE_CORE_SAMPLE_TYPES_H

typedef struct mano_pair {
    int first;
} mano_pair_t;

typedef enum mano_mode {
    MANO_MODE_A,
    MANO_MODE_B
} mano_mode_t;

#endif // MANO_ENGINE_CORE_SAMPLE_TYPES_H
"""


def _base() -> dict[str, str]:
    return {HEADER_PATH: BASE_HEADER, SOURCE_PATH: BASE_SOURCE}


def _cases() -> list[tuple[str, dict[str, str], dict[str, str]]]:
    cases: list[tuple[str, dict[str, str], dict[str, str]]] = []

    good = _base()
    bad = _base()

    bad["engine/src/core/extra.h"] = (
        "#ifndef MANO_ENGINE_CORE_EXTRA_H\n"
        "#define MANO_ENGINE_CORE_EXTRA_H\n"
        "\n"
        "#endif // MANO_ENGINE_CORE_EXTRA_H\n"
    )

    cases.append(("header-in-src", good, bad))

    good = _base()
    bad = _base()

    bad[HEADER_PATH] = BASE_HEADER.replace(
        "#define MANO_ENGINE_CORE_SAMPLE_H\n",
        "#define MANO_ENGINE_CORE_SAMPLE_H\n#pragma once\n",
    )

    cases.append(("pragma-once", good, bad))

    good = _base()
    bad = _base()

    bad[HEADER_PATH] = BASE_HEADER.replace(
        "#endif // MANO_ENGINE_CORE_SAMPLE_H", "#endif"
    )

    bad["engine/include/manotete/engine/core/wrong.h"] = (
        "#ifndef MANO_WRONG_H\n"
        "#define MANO_WRONG_H\n"
        "\n"
        "#endif // MANO_WRONG_H\n"
    )

    cases.append(("header-guard", good, bad))

    good = _base()
    bad = _base()

    bad[SOURCE_PATH] = BASE_SOURCE + (
        "\nstatic int helper_impl(int value) {\n    return value;\n}\n"
    )

    bad["engine/include/manotete/engine/core/thing_internal.h"] = (
        "#ifndef MANO_ENGINE_CORE_THING_INTERNAL_H\n"
        "#define MANO_ENGINE_CORE_THING_INTERNAL_H\n"
        "\n"
        "#endif // MANO_ENGINE_CORE_THING_INTERNAL_H\n"
    )

    cases.append(("internal-name", good, bad))

    good = _base()
    bad = _base()
    bad[SOURCE_PATH] = BASE_SOURCE + "\n/// Documentation in a source file.\n"
    cases.append(("doxygen-in-source", good, bad))

    good = _base()
    bad = _base()
    bad[SOURCE_PATH] = BASE_SOURCE + "\n// 中文注释\n"
    cases.append(("comment-language", good, bad))

    good = _base()
    bad = _base()

    bad[SOURCE_PATH] = BASE_SOURCE.replace(
        '#include "manotete/engine/core/sample.h"\n\n#include <stddef.h>',
        '#include <stddef.h>\n\n#include "manotete/engine/core/sample.h"',
    )

    bad["engine/src/core/quoted.c"] = '#include "SDL3/SDL.h"\n'
    cases.append(("include-order", good, bad))

    good = _base()
    bad = _base()
    bad[SOURCE_PATH] = BASE_SOURCE.replace("10U", "10u")
    cases.append(("numeric-suffix", good, bad))

    good = _base()
    bad = _base()

    bad[HEADER_PATH] = BASE_HEADER.replace(
        "#endif // MANO_ENGINE_CORE_SAMPLE_H",
        "static inline int mano_sample_helper(void) {\n    return 1;\n}\n\n"
        "#endif // MANO_ENGINE_CORE_SAMPLE_H",
    )

    cases.append(("header-definition", good, bad))

    good = _base()
    bad = _base()

    bad[SOURCE_PATH] = BASE_SOURCE.replace(
        '#include "manotete/engine/core/sample.h"',
        '#include "../../include/manotete/engine/core/sample.h"',
    )

    bad["engine/src/core/angled.c"] = "#include <manotete/engine/core/sample.h>\n"
    cases.append(("project-include-path", good, bad))

    good = _base()
    bad = _base()

    bad[SOURCE_PATH] = BASE_SOURCE + (
        "\nstatic void sample_null(void) {\n"
        "    int *pointer = nullptr;\n"
        "    (void)pointer;\n"
        "}\n"
        'extern "C" int mano_sample_extern;\n'
    )

    bad["engine/src/core/extra.cpp"] = "int main() { return 0; }\n"
    cases.append(("cpp-residue", good, bad))

    good = _base()
    good["engine/include/manotete/engine/core/sample_types.h"] = TYPES_HEADER

    good[HEADER_PATH] = (
        "#ifndef MANO_ENGINE_CORE_SAMPLE_H\n"
        "#define MANO_ENGINE_CORE_SAMPLE_H\n"
        "\n"
        "typedef struct mano_sample {\n"
        "    int target;\n"
        "} mano_sample_t;\n"
        "\n"
        "typedef struct mano_sample_result {\n"
        "    int status;\n"
        "    int value;\n"
        "} mano_sample_result_t;\n"
        "\n"
        "#endif // MANO_ENGINE_CORE_SAMPLE_H\n"
    )

    bad = _base()

    bad["engine/include/manotete/engine/core/two.h"] = (
        "#ifndef MANO_ENGINE_CORE_TWO_H\n"
        "#define MANO_ENGINE_CORE_TWO_H\n"
        "\n"
        "typedef struct mano_first {\n"
        "    int value;\n"
        "} mano_first_t;\n"
        "\n"
        "typedef struct mano_second {\n"
        "    int value;\n"
        "} mano_second_t;\n"
        "\n"
        "#endif // MANO_ENGINE_CORE_TWO_H\n"
    )

    cases.append(("single-struct-header", good, bad))

    good = _base()
    bad = _base()

    bad["engine/include/manotete/engine/core/pairs.h"] = (
        "#ifndef MANO_ENGINE_CORE_PAIRS_H\n"
        "#define MANO_ENGINE_CORE_PAIRS_H\n"
        "\n"
        "typedef struct mano_first {\n"
        "    int value;\n"
        "} mano_first_t;\n"
        "\n"
        "typedef struct mano_first_result {\n"
        "    int status;\n"
        "    int value;\n"
        "} mano_first_result_t;\n"
        "\n"
        "typedef struct mano_second {\n"
        "    int value;\n"
        "} mano_second_t;\n"
        "\n"
        "typedef struct mano_second_result {\n"
        "    int status;\n"
        "    int value;\n"
        "} mano_second_result_t;\n"
        "\n"
        "#endif // MANO_ENGINE_CORE_PAIRS_H\n"
    )

    cases.append(("single-struct-header", good, bad))

    good = _base()
    bad = _base()

    bad["engine/include/manotete/engine/core/unrelated.h"] = (
        "#ifndef MANO_ENGINE_CORE_UNRELATED_H\n"
        "#define MANO_ENGINE_CORE_UNRELATED_H\n"
        "\n"
        "typedef struct mano_first {\n"
        "    int value;\n"
        "} mano_first_t;\n"
        "\n"
        "typedef struct mano_other_result {\n"
        "    int status;\n"
        "    int value;\n"
        "} mano_other_result_t;\n"
        "\n"
        "#endif // MANO_ENGINE_CORE_UNRELATED_H\n"
    )

    cases.append(("single-struct-header", good, bad))

    good = _base()
    bad = _base()
    bad[SOURCE_PATH] = BASE_SOURCE + "\nstatic int sample_counter = 0;\n"
    cases.append(("mutable-file-static", good, bad))

    return cases


def _rules_for(files: dict[str, str]) -> set[str]:
    with tempfile.TemporaryDirectory() as directory:
        root = pathlib.Path(directory)

        for rel, content in files.items():
            path = root / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content, encoding="utf-8")

        scan = check.pipeline.scan_repository(root)
        return {violation.rule for violation in scan.violations}


def run() -> int:
    """Run every rule's compliant and violating samples and report the result."""
    failures: list[str] = []
    passed = 0
    cases = _cases()

    for rule, good, bad in cases:
        good_rules = _rules_for(good)
        bad_rules = _rules_for(bad)

        if good_rules:
            failures.append(f"{rule}: compliant sample reported {sorted(good_rules)}")
            continue

        if rule not in bad_rules:
            failures.append(
                f"{rule}: violating sample did not report it; got {sorted(bad_rules)}"
            )

            continue

        passed += 1

    for failure in failures:
        print(f"self-test failed: {failure}")

    total = len(cases)
    print(f"self-test: {passed}/{total} rule cases passed.")

    if failures:
        return 1

    return 0
