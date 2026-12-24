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

TEST_CASE("i18n text tables and language selection", "[i18n]") {
    SECTION("every key resolves in every language") {
        for (std::size_t language_index = 0; language_index < language_count;
             ++language_index) {
            i18n::locale::set_language(languages[language_index].code);

            for (std::size_t index = 0; index < key_count; ++index) {
                const auto text = i18n::tr(*keys[index]);
                REQUIRE(!text.empty());
                REQUIRE(text != *keys[index]);
            }
        }

        i18n::locale::set_language(default_language);
    }

    SECTION("set_language normalizes the code and falls back to the default") {
        const auto &options = i18n::locale::available_languages();
        REQUIRE(options.size() == language_count);

        for (std::size_t index = 0; index < options.size(); ++index) {
            REQUIRE(options.at(index).code == languages[index].code);
            REQUIRE_FALSE(options.at(index).name.empty());
        }

        i18n::locale::set_language("zh");
        const auto chinese = i18n::tr(i18n::key::gameTitle);
        i18n::locale::set_language("EN");
        REQUIRE(i18n::locale::language() == "en");
        REQUIRE(i18n::tr(i18n::key::gameTitle) != chinese);
        i18n::locale::set_language("zh-CN");
        REQUIRE(i18n::locale::language() == "zh");
        i18n::locale::set_language("zz_ZZ");
        REQUIRE(i18n::locale::language() == default_language);
    }

    SECTION("unknown keys stay verbatim and placeholders resolve") {
        i18n::locale::set_language("en");
        REQUIRE(i18n::tr("notARealKey") == "notARealKey");
        REQUIRE(i18n::locale::localize("a{notARealKey}b") == "a{notARealKey}b");

        const auto expected = std::string(i18n::tr(i18n::key::commonOk)) +
                              " / " + std::string(i18n::tr(i18n::key::admin));

        REQUIRE(i18n::locale::localize("{commonOk} / {admin}") == expected);

        i18n::locale::set_language(default_language);
    }
}
