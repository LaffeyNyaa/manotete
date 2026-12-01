#include "mano/engine/i18n/locale.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>
#include <string_view>

namespace {

using mano::engine::i18n::embedded::default_language;
using mano::engine::i18n::embedded::key_count;
using mano::engine::i18n::embedded::keys;
using mano::engine::i18n::embedded::language_count;
using mano::engine::i18n::embedded::languages;

} // namespace

TEST_CASE("i18n every key resolves in every language", "[i18n]") {
    for (std::size_t language_index = 0; language_index < language_count;
         ++language_index) {
        mano::engine::i18n::set_language(languages[language_index].code);

        for (std::size_t index = 0; index < key_count; ++index) {
            const std::string_view text = mano::engine::i18n::tr(keys[index]);
            REQUIRE(!text.empty());
            REQUIRE(text != keys[index]);
        }
    }
}

TEST_CASE("i18n switches the active language", "[i18n]") {
    mano::engine::i18n::set_language("zh");

    const std::string_view chinese =
        mano::engine::i18n::tr(mano::engine::i18n::key::gameTitle);

    mano::engine::i18n::set_language("en");

    const std::string_view english =
        mano::engine::i18n::tr(mano::engine::i18n::key::gameTitle);

    REQUIRE(mano::engine::i18n::language() == "en");
    REQUIRE(chinese != english);
}

TEST_CASE("i18n normalizes language codes", "[i18n]") {
    mano::engine::i18n::set_language("EN");
    REQUIRE(mano::engine::i18n::language() == "en");
    mano::engine::i18n::set_language("zh");
    REQUIRE(mano::engine::i18n::language() == "zh");
    mano::engine::i18n::set_language("zh_cn");
    REQUIRE(mano::engine::i18n::language() == "zh");
    mano::engine::i18n::set_language("zh-CN");
    REQUIRE(mano::engine::i18n::language() == "zh");
    mano::engine::i18n::set_language("zz_ZZ");
    REQUIRE(mano::engine::i18n::language() == default_language);
}

TEST_CASE("i18n keeps unknown keys verbatim", "[i18n]") {
    mano::engine::i18n::set_language("en");
    REQUIRE(mano::engine::i18n::tr("notARealKey") == "notARealKey");

    REQUIRE(mano::engine::i18n::localize("a{notARealKey}b") ==
            "a{notARealKey}b");
}

TEST_CASE("i18n resolves document placeholders", "[i18n]") {
    mano::engine::i18n::set_language("en");

    const std::string expected =
        std::string(mano::engine::i18n::tr(mano::engine::i18n::key::commonOk)) +
        " / " +
        std::string(mano::engine::i18n::tr(mano::engine::i18n::key::admin));

    REQUIRE(mano::engine::i18n::localize("{commonOk} / {admin}") == expected);
}

TEST_CASE("i18n lists available languages", "[i18n]") {
    const auto options = mano::engine::i18n::available_languages();
    REQUIRE(options.size() == language_count);

    for (std::size_t index = 0; index < options.size(); ++index) {
        REQUIRE(options[index].code == languages[index].code);
        REQUIRE(!options[index].name.empty());
    }
}
