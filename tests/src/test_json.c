#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/tests/test_harness.h"

static void check_round_trip(const char *text, const char *expected) {
    mano_json_t *root = NULL;

    MANO_REQUIRE(MANO_OK == mano_json_parse(text, strlen(text), &root));

    const mano_text_result_t dumped = mano_json_dump(root);
    MANO_REQUIRE(dumped.status == MANO_OK);
    MANO_CHECK_EQ_STR(expected, dumped.text);
    free(dumped.text);
    mano_json_destroy(root);
}

static void check_numbers_and_escapes(void) {
    static const char *const CASES[][2] = {
        {"0", "0"},
        {"-0.0", "0"},
        {"3.0", "3"},
        {"-42", "-42"},
        {"1.5", "1.5"},
        {"1e3", "1000"},
        {"2.5E+2", "250"},
        {"\"a\\\"b\\\\c\\/d\"", "\"a\\\"b\\\\c/d\""},
        {"\"\\b\\f\\n\\r\\t\"", "\"\\b\\f\\n\\r\\t\""},
        {"\"\\u0007\"", "\"\\u0007\""},
        {"\"\\uD83D\\uDE00\"", "\"\xF0\x9F\x98\x80\""},
        {"\"\\u4e2d\"", "\"\xE4\xB8\xAD\""},
    };

    for (size_t index = 0U; index < sizeof(CASES) / sizeof(CASES[0]); ++index) {
        check_round_trip(CASES[index][0], CASES[index][1]);
    }
}

static void check_rejections(void) {
    static const char *const CASES[] = {
        "",          " ",     "{",     "{\"a\":1,}", "[1,2,]", "[1 2]",
        "{\"a\" 1}", ".5",    "1e",    "tru",        "\"a",    "\"\\q\"",
        "\"\t\"",    "{} {}", "1e400", "{\"a\":1}}",
    };

    for (size_t index = 0U; index < sizeof(CASES) / sizeof(CASES[0]); ++index) {
        mano_json_t *root = NULL;

        MANO_CHECK(MANO_OK !=
                   mano_json_parse(CASES[index], strlen(CASES[index]), &root));

        MANO_CHECK(root == NULL);
    }

    const double bad_numbers[] = {INFINITY, -INFINITY, NAN};

    for (size_t index = 0U; index < 3U; ++index) {
        mano_json_t *node = mano_json_create_number(bad_numbers[index]);
        MANO_REQUIRE(node != NULL);
        const mano_text_result_t dumped = mano_json_dump(node);
        MANO_CHECK_EQ_INT(MANO_ERR_INVALID, dumped.status);
        MANO_CHECK(dumped.text == NULL);
        mano_json_destroy(node);
    }
}

static void check_structure_and_edit(void) {
    const char *text = " {\n  \"name\": \"Mano\",\n  \"list\": [1, true, null, "
                       "{\"k\": -2.5}],\n  \"empty\": {}\n}";

    mano_json_t *root = NULL;
    MANO_REQUIRE(MANO_OK == mano_json_parse(text, strlen(text), &root));

    MANO_CHECK_EQ_INT(MANO_JSON_OBJECT, root->kind);
    MANO_CHECK(mano_json_has(root, "name", 4U));
    MANO_CHECK(!mano_json_has(root, "absent", 6U));

    size_t members = 0U;

    for (const mano_json_t *member = root->child; member != NULL;
         member = member->next) {
        ++members;
    }

    MANO_CHECK_EQ_UINT(3U, members);

    const mano_json_t *list = mano_json_get(root, "list", 4U);
    MANO_REQUIRE(list != NULL && list->kind == MANO_JSON_ARRAY);

    size_t elements = 0U;

    for (const mano_json_t *element = list->child; element != NULL;
         element = element->next) {
        ++elements;
    }

    MANO_CHECK_EQ_UINT(4U, elements);

    const mano_json_t *name = mano_json_get(root, "name", 4U);
    MANO_REQUIRE(name != NULL && name->kind == MANO_JSON_STRING);
    MANO_CHECK_EQ_UINT(4U, name->text_size);
    MANO_CHECK_EQ_STR("Mano", name->text);

    // Replacing a key keeps its position and releases the previous child.
    MANO_CHECK_EQ_INT(
        MANO_OK, mano_json_set(root, "name", 4U, mano_json_create_bool(false)));

    MANO_CHECK_EQ_INT(MANO_JSON_BOOL, mano_json_get(root, "name", 4U)->kind);

    // A child the object refuses stays with its caller.
    mano_json_t *orphan = mano_json_create_null();
    MANO_CHECK_EQ_INT(MANO_ERR_INVALID, mano_json_set(root, "self", 4U, root));
    MANO_CHECK_EQ_INT(MANO_ERR_INVALID, mano_json_array_push(root, orphan));
    mano_json_destroy(orphan);

    const mano_text_result_t dumped = mano_json_dump(root);
    MANO_REQUIRE(dumped.status == MANO_OK);

    MANO_CHECK_EQ_STR(
        "{\"name\":false,\"list\":[1,true,null,{\"k\":-2.5}],\"empty\":{}}",
        dumped.text);

    free(dumped.text);
    mano_json_destroy(root);
}

void mano_tests_json_round_trip(void) {
    check_numbers_and_escapes();
    check_rejections();
    check_structure_and_edit();
}
