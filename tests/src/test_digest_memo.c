#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/digest_memo.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/tests/test_harness.h"

static mano_sha256_digest_t digest_of(const char *text) {
    return mano_sha256_hash(text, strlen(text));
}

static bool same_digest(mano_sha256_digest_t left, mano_sha256_digest_t right) {
    return memcmp(left.bytes, right.bytes, sizeof(left.bytes)) == 0;
}

static void check_file_name(void) {
    const char *path = "models/model.gguf";

    const mano_text_result_t name =
        mano_digest_memo_file_name(path, strlen(path));

    MANO_REQUIRE(name.status == MANO_OK);
    MANO_CHECK_EQ_UINT(68U, strlen(name.text));

    char hex[65] = {0};
    char expected[69] = {0};
    mano_sha256_hex(digest_of(path), hex);
    memcpy(expected, hex, 64U);
    memcpy(expected + 64U, ".bin", 5U);
    MANO_CHECK_EQ_STR(expected, name.text);
    free(name.text);

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID,
                      mano_digest_memo_file_name(NULL, 1U).status);
}

static void check_record_round_trip(void) {
    const mano_digest_memo_entry_t source = {
        .size = 123U,
        .modified = -1,
        .digest = digest_of("the model"),
    };

    uint8_t record[MANO_DIGEST_MEMO_RECORD_SIZE] = {0};
    size_t written = 0U;

    MANO_REQUIRE(MANO_OK == mano_digest_memo_encode(&source, record,
                                                    sizeof(record), &written));

    MANO_CHECK_EQ_UINT(sizeof(record), written);
    MANO_CHECK(memcmp(record, "MANOTETEDMEM", 12U) == 0);
    MANO_CHECK_EQ_UINT(1U, record[12U]);

    mano_digest_memo_entry_t parsed = {0};

    MANO_REQUIRE(MANO_OK ==
                 mano_digest_memo_decode(record, sizeof(record), &parsed));

    MANO_CHECK_EQ_UINT(source.size, parsed.size);
    MANO_CHECK_EQ_INT(source.modified, parsed.modified);
    MANO_CHECK(same_digest(source.digest, parsed.digest));

    // A wrong length, damaged magic or different revision reads as a miss.
    MANO_CHECK_EQ_INT(
        MANO_ERR_PARSE,
        mano_digest_memo_decode(record, sizeof(record) - 1U, &parsed));

    record[0U] ^= 0xFFU;

    MANO_CHECK_EQ_INT(MANO_ERR_PARSE,
                      mano_digest_memo_decode(record, sizeof(record), &parsed));

    record[0U] ^= 0xFFU;
    record[12U] = 2U;

    MANO_CHECK_EQ_INT(MANO_ERR_PARSE,
                      mano_digest_memo_decode(record, sizeof(record), &parsed));

    MANO_CHECK_EQ_INT(MANO_ERR_RANGE,
                      mano_digest_memo_encode(&source, record,
                                              sizeof(record) - 1U, &written));

    MANO_CHECK_EQ_INT(
        MANO_ERR_INVALID,
        mano_digest_memo_encode(NULL, record, sizeof(record), &written));

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID,
                      mano_digest_memo_decode(NULL, sizeof(record), &parsed));
}

static void check_memo_lifecycle(void) {
    const char *root = mano_tests_temp_dir();

    const mano_text_result_t dir =
        mano_file_join(root, strlen(root), "digest-memo", 11U);

    const mano_text_result_t model =
        mano_file_join(dir.text, strlen(dir.text), "model.gguf", 10U);

    MANO_REQUIRE(dir.status == MANO_OK && model.status == MANO_OK);

    (void)mano_file_io_remove_tree_quiet(dir.text, strlen(dir.text));

    mano_digest_memo_t *memo = NULL;

    MANO_REQUIRE(MANO_OK ==
                 mano_digest_memo_create(dir.text, strlen(dir.text), &memo));

    const char *first = "first content";

    MANO_REQUIRE(MANO_OK == mano_file_io_write_text(model.text,
                                                    strlen(model.text), first,
                                                    strlen(first)));

    mano_sha256_digest_t computed = {{0}};

    MANO_REQUIRE(MANO_OK == mano_digest_memo_digest(memo, model.text,
                                                    strlen(model.text),
                                                    &computed));

    MANO_CHECK(same_digest(digest_of(first), computed));

    const mano_text_result_t memo_name =
        mano_digest_memo_file_name(model.text, strlen(model.text));

    MANO_REQUIRE(memo_name.status == MANO_OK);

    const mano_text_result_t memo_path = mano_file_join(
        dir.text, strlen(dir.text), memo_name.text, strlen(memo_name.text));

    MANO_REQUIRE(memo_path.status == MANO_OK);

    bool exists = false;

    MANO_CHECK(MANO_OK == mano_file_io_exists(memo_path.text,
                                              strlen(memo_path.text), &exists));

    MANO_CHECK(exists);

    // A longer file cannot match the memo's size stamp and is hashed again by
    // a fresh handle (a live handle answers from its session cache).
    const char *second = "a much longer content";

    MANO_REQUIRE(MANO_OK == mano_file_io_write_text(model.text,
                                                    strlen(model.text), second,
                                                    strlen(second)));

    mano_digest_memo_destroy(memo);

    MANO_REQUIRE(MANO_OK ==
                 mano_digest_memo_create(dir.text, strlen(dir.text), &memo));

    mano_sha256_digest_t resized = {{0}};

    MANO_REQUIRE(MANO_OK == mano_digest_memo_digest(memo, model.text,
                                                    strlen(model.text),
                                                    &resized));

    MANO_CHECK(same_digest(digest_of(second), resized));
    mano_digest_memo_destroy(memo);

    // A damaged memo is a miss rather than an error, and the hash repairs it.
    MANO_REQUIRE(MANO_OK == mano_file_io_write_text(memo_path.text,
                                                    strlen(memo_path.text),
                                                    "not a digest memo", 17U));

    MANO_REQUIRE(MANO_OK ==
                 mano_digest_memo_create(dir.text, strlen(dir.text), &memo));

    mano_sha256_digest_t repaired = {{0}};

    MANO_REQUIRE(MANO_OK == mano_digest_memo_digest(memo, model.text,
                                                    strlen(model.text),
                                                    &repaired));

    MANO_CHECK(same_digest(digest_of(second), repaired));
    mano_digest_memo_destroy(memo);

    MANO_CHECK(MANO_OK ==
               mano_file_io_remove_tree_quiet(dir.text, strlen(dir.text)));

    free(memo_path.text);
    free(memo_name.text);
    free(model.text);
    free(dir.text);
}

void mano_tests_digest_memo(void) {
    check_file_name();
    check_record_round_trip();
    check_memo_lifecycle();
    MANO_CHECK_EQ_INT(MANO_ERR_INVALID, mano_digest_memo_create("", 0U, NULL));
    mano_digest_memo_destroy(NULL);
}
