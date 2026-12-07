#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/inference/log_forward.h"

TEST_CASE("every inference log stage resolves to localized text",
          "[inference][i18n]") {
    constexpr int last_stage =
        static_cast<int>(mano_log_stage::Code2WavResetError);

    for (const char *language : {"en", "zh"}) {
        mano::engine::i18n::set_language(language);

        for (int code = 0; code <= last_stage; ++code) {
            const std::string_view key = mano::engine::inference::log_stage_key(
                static_cast<mano_log_stage>(code));

            REQUIRE_FALSE(key.empty());
            const std::string_view text = mano::engine::i18n::tr(key);
            REQUIRE_FALSE(text.empty());
            REQUIRE(text != key);
        }
    }
}

TEST_CASE("inference failure stages keep dedicated keys", "[inference][i18n]") {
    using mano::engine::i18n::key::logInferenceCode2WavResetError;
    using mano::engine::i18n::key::logInferenceGpuDeviceCreateFailed;
    using mano::engine::i18n::key::logInferenceTranslationGpuAttachFailed;
    using mano::engine::i18n::key::logInferenceTranslationRequestInvalid;

    const std::pair<mano_log_stage, std::string_view> cases[]{
        {mano_log_stage::TranslationRequestInvalid,
         logInferenceTranslationRequestInvalid},

        {mano_log_stage::TranslationGpuAttachFailed,
         logInferenceTranslationGpuAttachFailed},

        {mano_log_stage::GpuDeviceCreateFailed,
         logInferenceGpuDeviceCreateFailed},

        {mano_log_stage::Code2WavResetError, logInferenceCode2WavResetError},
    };

    for (const auto &[stage, expected] : cases) {
        REQUIRE(mano::engine::inference::log_stage_key(stage) == expected);
    }
}
