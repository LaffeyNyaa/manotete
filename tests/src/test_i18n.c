#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/tests/test_harness.h"

#include "locales_embedded.h"

static void check_languages(void) {
    mano_locale_t *locale = mano_locale_create();
    MANO_REQUIRE(locale != NULL);

    MANO_CHECK_EQ_STR(mano_i18n_embedded_default_language,
                      mano_locale_language(locale));

    MANO_CHECK_EQ_UINT(mano_i18n_embedded_language_count,
                       mano_locale_language_count(locale));

    const mano_language_option_t *first = mano_locale_language_at(locale, 0U);
    MANO_REQUIRE(first != NULL);
    MANO_CHECK_EQ_STR(mano_i18n_embedded_languages[0].code, first->code);
    MANO_CHECK(first->name != NULL && first->name[0] != '\0');

    MANO_CHECK(mano_locale_language_at(
                   locale, mano_i18n_embedded_language_count) == NULL);

    MANO_CHECK(mano_locale_language_at(NULL, 0U) == NULL);

    // The process-wide locale is a singleton and translates log keys.
    mano_locale_t *instance = mano_locale_instance();
    MANO_REQUIRE(instance != NULL);
    MANO_CHECK(instance == mano_locale_instance());

    MANO_CHECK(mano_locale_log_translate("logFileUnavailable", 18U, instance) !=
               NULL);

    MANO_CHECK(mano_locale_log_translate("logFileUnavailable", 18U, NULL) ==
               NULL);

    mano_locale_destroy(locale);
}

static void check_selection_and_lookup(void) {
    mano_locale_t *locale = mano_locale_create();
    MANO_REQUIRE(locale != NULL);

    const char *english = mano_locale_tr(locale, "logFileUnavailable", 18U);
    MANO_REQUIRE(english != NULL);

    MANO_CHECK_EQ_INT(MANO_OK, mano_locale_set_language(locale, "zh", 2U));
    MANO_CHECK_EQ_STR("zh", mano_locale_language(locale));

    const char *chinese = mano_locale_tr(locale, "logFileUnavailable", 18U);
    MANO_REQUIRE(chinese != NULL);
    MANO_CHECK(strcmp(english, chinese) != 0);

    MANO_CHECK(mano_locale_tr(locale, "noSuchKeyEver", 13U) == NULL);

    // An unsupported code falls back to the default; an empty one is invalid.
    MANO_CHECK_EQ_INT(MANO_OK, mano_locale_set_language(locale, "zz_ZZ", 5U));

    MANO_CHECK_EQ_STR(mano_i18n_embedded_default_language,
                      mano_locale_language(locale));

    MANO_CHECK_EQ_INT(MANO_ERR_INVALID,
                      mano_locale_set_language(locale, "", 0U));

    const mano_text_result_t expanded =
        mano_locale_localize(locale, "{logFileUnavailable}", 20U);

    MANO_REQUIRE(expanded.status == MANO_OK);

    MANO_CHECK_EQ_STR(mano_locale_tr(locale, "logFileUnavailable", 18U),
                      expanded.text);

    free(expanded.text);

    const mano_text_result_t tail = mano_locale_localize(locale, "tail{a", 6U);
    MANO_REQUIRE(tail.status == MANO_OK);
    MANO_CHECK_EQ_STR("tail{a", tail.text);
    free(tail.text);
    mano_locale_destroy(locale);
}

static void check_codepoints_and_format(void) {
    mano_locale_t *locale = mano_locale_create();
    MANO_REQUIRE(locale != NULL);

    const char *text = "a\xE4\xB8\xAD\xF0\x9F\x98\x80";

    const mano_codepoints_result_t points =
        mano_locale_codepoints_of(text, strlen(text));

    MANO_REQUIRE(points.status == MANO_OK);
    MANO_CHECK_EQ_UINT(3U, points.count);
    MANO_CHECK_EQ_UINT(0x61U, points.points[0]);
    MANO_CHECK_EQ_UINT(0x4E2DU, points.points[1]);
    MANO_CHECK_EQ_UINT(0x1F600U, points.points[2]);
    free(points.points);

    const mano_codepoints_result_t all = mano_locale_codepoints(locale);
    MANO_REQUIRE(all.status == MANO_OK);
    MANO_CHECK(all.count > 100U);
    free(all.points);

    const mano_text_result_t formatted =
        mano_locale_format(locale, "logFileUnavailable", "boom");

    MANO_REQUIRE(formatted.status == MANO_OK);
    MANO_CHECK(strstr(formatted.text, "boom") != NULL);
    free(formatted.text);

    const mano_text_result_t empty_arg =
        mano_locale_format(locale, "logFileUnavailable", "");

    MANO_REQUIRE(empty_arg.status == MANO_OK);
    MANO_CHECK(strstr(empty_arg.text, "Log file unavailable") != NULL);
    free(empty_arg.text);
    mano_locale_destroy(locale);
}

static void check_detection(void) {
    SDL_SetHint(SDL_HINT_PREFERRED_LOCALES, "zh_CN,en_GB");

    mano_locale_t *locale = mano_locale_create();

    const mano_text_result_t detected =
        locale != NULL ? mano_locale_detect(locale)
                       : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

    MANO_CHECK(locale != NULL);
    MANO_CHECK_EQ_INT(MANO_OK, detected.status);

    if (detected.status == MANO_OK) {
        MANO_CHECK_EQ_STR("zh", detected.text);
    }

    free(detected.text);
    mano_locale_destroy(locale);
    SDL_ResetHint(SDL_HINT_PREFERRED_LOCALES);
}

void mano_tests_i18n(void) {
    check_languages();
    check_selection_and_lookup();
    check_codepoints_and_format();
    check_detection();
}
