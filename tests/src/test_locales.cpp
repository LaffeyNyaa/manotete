#include <cstddef>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"

namespace {

namespace i18n = manotete::engine::i18n;

using i18n::embedded::default_language;
using i18n::embedded::key_count;
using i18n::embedded::keys;
using i18n::embedded::language_count;
using i18n::embedded::languages;

} // namespace

TEST_CASE("i18n every key resolves in every language", "[i18n]") {
    for (std::size_t language_index = 0; language_index < language_count;
         ++language_index) {
        i18n::set_language(languages[language_index].code);

        for (std::size_t index = 0; index < key_count; ++index) {
            const std::string_view text = i18n::tr(keys[index]);
            REQUIRE(!text.empty());
            REQUIRE(text != keys[index]);
        }
    }
}

TEST_CASE("i18n switches and normalizes the active language", "[i18n]") {
    i18n::set_language("zh");
    const std::string_view chinese = i18n::tr(i18n::key::gameTitle);

    i18n::set_language("EN");
    const std::string_view english = i18n::tr(i18n::key::gameTitle);
    REQUIRE(i18n::language() == "en");
    REQUIRE(chinese != english);

    i18n::set_language("zh");
    REQUIRE(i18n::language() == "zh");
    i18n::set_language("zh_cn");
    REQUIRE(i18n::language() == "zh");
    i18n::set_language("zh-CN");
    REQUIRE(i18n::language() == "zh");
    i18n::set_language("zz_ZZ");
    REQUIRE(i18n::language() == default_language);
}

TEST_CASE("i18n keeps unknown keys and resolves placeholders", "[i18n]") {
    i18n::set_language("en");
    REQUIRE(i18n::tr("notARealKey") == "notARealKey");
    REQUIRE(i18n::localize("a{notARealKey}b") == "a{notARealKey}b");

    const std::string expected = std::string(i18n::tr(i18n::key::commonOk)) +
                                 " / " +
                                 std::string(i18n::tr(i18n::key::admin));

    REQUIRE(i18n::localize("{commonOk} / {admin}") == expected);
}

TEST_CASE("i18n lists available languages", "[i18n]") {
    const auto options = i18n::available_languages();
    REQUIRE(options.size() == language_count);

    for (std::size_t index = 0; index < options.size(); ++index) {
        REQUIRE(options[index].code == languages[index].code);
        REQUIRE(!options[index].name.empty());
    }
}
