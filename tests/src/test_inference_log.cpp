#include <string_view>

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

    REQUIRE(mano::engine::inference::log_stage_key(
                mano_log_stage::TranslationRequestInvalid) ==
            logInferenceTranslationRequestInvalid);

    REQUIRE(mano::engine::inference::log_stage_key(
                mano_log_stage::TranslationGpuAttachFailed) ==
            logInferenceTranslationGpuAttachFailed);

    REQUIRE(mano::engine::inference::log_stage_key(
                mano_log_stage::GpuDeviceCreateFailed) ==
            logInferenceGpuDeviceCreateFailed);

    REQUIRE(mano::engine::inference::log_stage_key(
                mano_log_stage::Code2WavResetError) ==
            logInferenceCode2WavResetError);
}
