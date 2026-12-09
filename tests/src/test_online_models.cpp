#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/tokenhub.h"
#include "manotete/game/ui/online_config_fields.h"

TEST_CASE("speech and translation model menus list every model and round-trip",
          "[online_models]") {
    namespace fields = manotete::game::ui::online_config_fields;

    struct menu_case {
        fields::stage stage;
        std::string_view provider;
        std::vector<std::string> (*ids)(int);
        std::vector<std::string> expected;
    };

    const std::vector<menu_case> cases{
        {fields::stage::Tts,
         "dashscope-cn-beijing",
         &fields::tts_model_ids,

         {"cosyvoice-v3.5-plus", "cosyvoice-v3.5-flash",
          "qwen-audio-3.1-tts-plus", "qwen-audio-3.1-tts-flash"}},

        {fields::stage::Mt,
         "dashscope-cn-beijing",
         &fields::mt_model_ids,
         {"qwen-mt-plus", "qwen-mt-flash", "qwen-mt-lite"}},

        {fields::stage::Mt,
         "tokenhub-cn-guangzhou",
         &fields::mt_model_ids,
         {"hy-mt3-lite", "hy-mt3-plus", "hy-mt3-pro"}}};

    for (const menu_case &data : cases) {
        const int p = fields::provider_index_of(data.stage, data.provider);

        REQUIRE(data.ids(p) == data.expected);
        REQUIRE(fields::model_id_at(data.stage, p, 0) == data.expected.front());

        for (const std::string &id : data.expected) {
            const int index = fields::model_index_of(data.stage, p, id);
            REQUIRE(fields::model_id_at(data.stage, p, index) == id);
        }
    }
}

TEST_CASE("every chat provider lists its bots models and round-trips",
          "[online_models]") {
    namespace fields = manotete::game::ui::online_config_fields;

    const std::vector<std::pair<std::string, std::vector<std::string>>>

        expected{{"dashscope-cn-beijing",

                  {"qwen3.8-flash", "qwen3.8-max", "qwen4-max",
                   "deepseek-v4.1-flash"}},

                 {"tokenhub-cn-guangzhou",
                  {"hy4-flash", "hy4", "deepseek-v4.1-flash-1017"}},

                 {"deepseek", {"deepseek-flash"}}};

    for (const auto &[provider_id, models] : expected) {
        const int p =
            fields::provider_index_of(fields::stage::Bots, provider_id);

        REQUIRE(fields::bots_model_ids(p) == models);

        for (const std::string &id : models) {
            const int index =
                fields::model_index_of(fields::stage::Bots, p, id);

            REQUIRE(fields::model_id_at(fields::stage::Bots, p, index) == id);
        }
    }
}
