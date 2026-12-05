#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "mano/engine/online/dashscope.h"
#include "mano/engine/online/tokenhub.h"
#include "mano/game/ui/online_config_fields.h"

TEST_CASE("DashScope speech model menu lists every model and round-trips",
          "[online_models]") {
    namespace fields = mano::game::ui::online_config_fields;

    const int p =
        fields::provider_index_of(fields::stage::Tts, "dashscope-cn-beijing");

    const std::vector<std::string> expected{
        "cosyvoice-v3.5-plus", "cosyvoice-v3.5-flash",
        "qwen-audio-3.1-tts-plus", "qwen-audio-3.1-tts-flash"};

    const std::vector<std::string> actual = fields::tts_model_ids(p);

    REQUIRE(actual == expected);

    REQUIRE(fields::model_id_at(fields::stage::Tts, p, 0) ==
            "cosyvoice-v3.5-plus");

    for (const std::string &id : expected) {
        const int index = fields::model_index_of(fields::stage::Tts, p, id);
        REQUIRE(fields::model_id_at(fields::stage::Tts, p, index) == id);
    }
}

TEST_CASE("DashScope translation model menu lists every model and round-trips",
          "[online_models]") {
    namespace fields = mano::game::ui::online_config_fields;

    const int p =
        fields::provider_index_of(fields::stage::Mt, "dashscope-cn-beijing");

    const std::vector<std::string> expected{"qwen-mt-plus", "qwen-mt-flash",
                                            "qwen-mt-lite"};

    const std::vector<std::string> actual = fields::mt_model_ids(p);

    REQUIRE(actual == expected);

    for (const std::string &id : expected) {
        const int index = fields::model_index_of(fields::stage::Mt, p, id);
        REQUIRE(fields::model_id_at(fields::stage::Mt, p, index) == id);
    }
}

TEST_CASE("TokenHub translation model menu lists every model and round-trips",
          "[online_models]") {
    namespace fields = mano::game::ui::online_config_fields;

    const int p =
        fields::provider_index_of(fields::stage::Mt, "tokenhub-cn-guangzhou");

    const std::vector<std::string> expected{"hy-mt3-lite", "hy-mt3-plus",
                                            "hy-mt3-pro"};

    const std::vector<std::string> actual = fields::mt_model_ids(p);

    REQUIRE(actual == expected);

    for (const std::string &id : expected) {
        const int index = fields::model_index_of(fields::stage::Mt, p, id);
        REQUIRE(fields::model_id_at(fields::stage::Mt, p, index) == id);
    }
}

TEST_CASE("every chat provider lists its bots models and round-trips",
          "[online_models]") {
    namespace fields = mano::game::ui::online_config_fields;

    const std::vector<std::pair<std::string, std::vector<std::string>>>
        expected{
            {"dashscope-cn-beijing",

             {"qwen3.8-flash", "qwen3.8-max", "qwen4-max",
              "deepseek-v4.1-flash"}},

            {"tokenhub-cn-guangzhou",
             {"hy4-flash", "hy4", "deepseek-v4.1-flash-1017"}},

            {"deepseek", {"deepseek-flash"}},
    };

    for (const auto &[provider_id, models] : expected) {
        const int p =
            fields::provider_index_of(fields::stage::Bots, provider_id);

        const std::vector<std::string> actual = fields::bots_model_ids(p);

        REQUIRE(actual == models);

        for (const std::string &id : models) {
            const int index =
                fields::model_index_of(fields::stage::Bots, p, id);

            REQUIRE(fields::model_id_at(fields::stage::Bots, p, index) == id);
        }
    }
}
