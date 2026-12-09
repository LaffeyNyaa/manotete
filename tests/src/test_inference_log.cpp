#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/log_forward.h"

TEST_CASE("every inference log stage resolves to localized text",
          "[inference][i18n]") {
    constexpr int last_stage =
        static_cast<int>(manotete_log_stage::Code2WavResetError);

    for (const char *language : {"en", "zh"}) {
        manotete::engine::i18n::set_language(language);

        for (int code = 0; code <= last_stage; ++code) {
            const std::string_view key =
                manotete::engine::inference::log_stage_key(
                    static_cast<manotete_log_stage>(code));

            REQUIRE_FALSE(key.empty());
            const std::string_view text = manotete::engine::i18n::tr(key);
            REQUIRE_FALSE(text.empty());
            REQUIRE(text != key);
        }
    }
}

TEST_CASE("inference failure stages keep dedicated keys", "[inference][i18n]") {
    using manotete::engine::i18n::key::logInferenceCode2WavResetError;
    using manotete::engine::i18n::key::logInferenceGpuDeviceCreateFailed;
    using manotete::engine::i18n::key::logInferenceTranslationGpuAttachFailed;
    using manotete::engine::i18n::key::logInferenceTranslationRequestInvalid;

    const std::pair<manotete_log_stage, std::string_view> cases[]{
        {manotete_log_stage::TranslationRequestInvalid,
         logInferenceTranslationRequestInvalid},

        {manotete_log_stage::TranslationGpuAttachFailed,
         logInferenceTranslationGpuAttachFailed},

        {manotete_log_stage::GpuDeviceCreateFailed,
         logInferenceGpuDeviceCreateFailed},

        {manotete_log_stage::Code2WavResetError,
         logInferenceCode2WavResetError},
    };

    for (const auto &[stage, expected] : cases) {
        REQUIRE(manotete::engine::inference::log_stage_key(stage) == expected);
    }
}
