#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/game/about/document.h"
#include "manotete/game/about/document_format.h"
#include "manotete/game/about/embedded_documents.h"
#include "manotete/tests/test_harness.h"

static void check_license_format(void) {
    const char *input = "line one\r\nline two\n\n  next\tline  \n";

    const mano_text_result_t formatted =
        mano_about_format_license(input, strlen(input));

    MANO_REQUIRE(formatted.status == MANO_OK);
    MANO_CHECK_EQ_STR("line one line two\n\nnext line", formatted.text);
    free(formatted.text);

    const char *controls = "\talpha\tbeta\x0C\r\n\t\tgamma\n";

    const mano_text_result_t normalized =
        mano_about_format_license(controls, strlen(controls));

    MANO_REQUIRE(normalized.status == MANO_OK);
    MANO_CHECK_EQ_STR("alpha beta gamma", normalized.text);
    free(normalized.text);

    const char *symbols = "\xC2\xA9 2024 \xE2\x80\x94 A\nB";

    const mano_text_result_t folded =
        mano_about_document_format_license(symbols, strlen(symbols));

    MANO_REQUIRE(folded.status == MANO_OK);
    MANO_CHECK_EQ_STR("(c) 2024  -  A B", folded.text);
    free(folded.text);

    const char *dropped = "a\xE4\xB8\xAD"
                          "b";

    const mano_text_result_t plain =
        mano_about_format_license(dropped, strlen(dropped));

    MANO_REQUIRE(plain.status == MANO_OK);
    MANO_CHECK_EQ_STR("ab", plain.text);
    free(plain.text);

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID,
                      mano_about_format_license(NULL, 1U).status);
}

static void check_markdown_format(void) {
    const char *markdown =
        "# Heading\n\n"
        "- item [site](https://example.com) and `code` and **bold**\n"
        "> quoted\n"
        "continuation\n"
        "[plain](relative)\n";

    const mano_text_result_t formatted =
        mano_about_format_markdown(markdown, strlen(markdown));

    MANO_REQUIRE(formatted.status == MANO_OK);

    MANO_CHECK_EQ_STR(
        "Heading\n\n- item site (https://example.com) and code and bold quoted "
        "continuation plain",
        formatted.text);

    free(formatted.text);

    const char *offer = "## Two\n\nBody";

    const mano_text_result_t entry =
        mano_about_document_format_markdown(offer, strlen(offer));

    MANO_REQUIRE(entry.status == MANO_OK);
    MANO_CHECK_EQ_STR("Two\n\nBody", entry.text);
    free(entry.text);
}

static void check_embedded_documents(void) {
    MANO_CHECK(mano_about_embedded_license_present("LICENSE.txt", 11U));
    MANO_CHECK(mano_about_embedded_license_present("SOURCE_OFFER.md", 15U));
    MANO_CHECK(!mano_about_embedded_documents_contains("", 0U));

    MANO_CHECK(
        !mano_about_embedded_license_present("no-such-document.txt", 20U));

    mano_about_embedded_documents_t *documents =
        mano_about_embedded_documents_create();

    MANO_REQUIRE(documents != NULL);

    size_t size = 1U;

    MANO_CHECK(mano_about_embedded_documents_text(documents, "no-such.txt", 11U,
                                                  &size) == NULL);

    MANO_CHECK_EQ_UINT(0U, size);

    const char *offer = mano_about_embedded_documents_text(
        documents, "SOURCE_OFFER.md", 15U, &size);

    MANO_REQUIRE(offer != NULL);
    MANO_CHECK(size > 14U && memcmp(offer, "# Source Offer", 14U) == 0);

    const char *license =
        mano_about_embedded_documents_license_text("LICENSE.txt", 11U, &size);

    MANO_REQUIRE(license != NULL);

    MANO_CHECK(size > 23U &&
               memcmp(license, "                    GNU", 23U) == 0);

    mano_about_embedded_documents_destroy(documents);
    mano_about_embedded_documents_destroy(NULL);
}

void mano_tests_game_about(void) {
    check_license_format();
    check_markdown_format();
    check_embedded_documents();
}
