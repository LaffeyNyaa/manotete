#include <array>
#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/log_forward.h"

namespace {
using manotete::engine::i18n::key::logInferenceGpuDeviceCreateFailed;
using manotete::engine::i18n::key::logInferenceTranslationGpuAttachFailed;
using manotete::engine::i18n::key::logInferenceTranslationRequestInvalid;
using manotete::engine::inference::log_stage_key;
} // namespace

TEST_CASE("inference log stages resolve to localized text",
          "[inference][i18n]") {
    SECTION("failure stages keep dedicated keys") {
        const std::array cases =
            std::to_array<std::pair<manotete_log_stage, std::string_view>>({
                {
                    manotete_log_stage::TranslationRequestInvalid,
                    logInferenceTranslationRequestInvalid,
                },

                {
                    manotete_log_stage::TranslationGpuAttachFailed,
                    logInferenceTranslationGpuAttachFailed,
                },

                {
                    manotete_log_stage::GpuDeviceCreateFailed,
                    logInferenceGpuDeviceCreateFailed,
                },
            });

        for (const auto &[stage, expected] : cases) {
            REQUIRE(log_stage_key(stage) == expected);
        }
    }
}
