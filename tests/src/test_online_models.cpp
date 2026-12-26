#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/ui/online_config_fields.h"

TEST_CASE("online config model menus list every model and round-trip",
          "[online_models]") {
    namespace fields = manotete::game::ui::online_config_fields;

    SECTION("speech and translation menus follow the provider") {
        struct menu_case {
            fields::stage stage;
            std::string_view provider;
            std::vector<std::string> (*ids)(int);
            std::vector<std::string> expected;
        };

        const std::vector<menu_case> cases{
            {
                .stage = fields::stage::Tts,
                .provider = "dashscope-cn-beijing",
                .ids = &fields::tts_model_ids,
                .expected =
                    {
                        "cosyvoice-v3.5-plus",
                        "cosyvoice-v3.5-flash",
                        "qwen-audio-3.1-tts-plus",
                        "qwen-audio-3.1-tts-flash",
                    },
            },
            {
                .stage = fields::stage::Mt,
                .provider = "dashscope-cn-beijing",
                .ids = &fields::mt_model_ids,
                .expected = {"qwen-mt-plus", "qwen-mt-flash", "qwen-mt-lite"},
            },
            {
                .stage = fields::stage::Mt,
                .provider = "tokenhub-cn-guangzhou",
                .ids = &fields::mt_model_ids,
                .expected = {"hy-mt3-lite", "hy-mt3-plus", "hy-mt3-pro"},
            },
        };

        for (const menu_case &data : cases) {
            const int provider =
                fields::provider_index_of(data.stage, data.provider);

            REQUIRE(data.ids(provider) == data.expected);

            for (const std::string &id : data.expected) {
                const int index =
                    fields::model_index_of(data.stage, provider, id);

                REQUIRE(fields::model_id_at(data.stage, {provider, index}) ==
                        id);
            }
        }
    }

    SECTION("every chat provider lists its bots models") {
        const std::vector<std::pair<std::string, std::vector<std::string>>>

            expected{
                {
                    "dashscope-cn-beijing",
                    {
                        "qwen3.8-flash",
                        "qwen3.8-max",
                        "qwen4-max",
                        "deepseek-v4.1-flash",
                    },
                },
                {
                    "tokenhub-cn-guangzhou",
                    {"hy4-flash", "deepseek/deepseek-flash"},
                },
                {"deepseek", {"deepseek-flash"}},
        };

        for (const auto &[provider_id, models] : expected) {
            const int provider =
                fields::provider_index_of(fields::stage::Bots, provider_id);

            REQUIRE(fields::bots_model_ids(provider) == models);

            for (const std::string &id : models) {
                const int index =
                    fields::model_index_of(fields::stage::Bots, provider, id);

                REQUIRE(fields::model_id_at(fields::stage::Bots,
                                            {provider, index}) == id);
            }
        }
    }

    SECTION("TokenHub chat models contain only the two supported ids") {
        const int provider = fields::provider_index_of(fields::stage::Bots,
                                                       "tokenhub-cn-guangzhou");

        REQUIRE(
            fields::bots_model_ids(provider) ==
            std::vector<std::string>{"hy4-flash", "deepseek/deepseek-flash"});

        REQUIRE(fields::model_index_of(fields::stage::Bots, provider,
                                       "hy4-flash") == 0);

        REQUIRE(fields::model_index_of(fields::stage::Bots, provider,
                                       "deepseek/deepseek-flash") == 1);

        REQUIRE(fields::model_index_of(fields::stage::Bots, provider,
                                       "hy4.1-flash") == 0);

        REQUIRE(fields::model_id_at(fields::stage::Bots, {provider, 1}) ==
                "deepseek/deepseek-flash");
    }
}
