#include <algorithm>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/ui/online_config_fields.h"

namespace manotete::game::ui::online_config_fields {
namespace {
std::vector<std::string> collect_model_ids(const auto &ids) {
    std::vector<std::string> models;
    models.reserve(std::size(ids));

    std::ranges::transform(ids, std::back_inserter(models),
                           [](std::string_view id) { return std::string(id); });

    return models;
}
} // namespace

std::vector<std::string> tts_model_ids(int provider_index) {
    if (provider_id_at(stage::Tts, provider_index) ==
        engine::online::fishaudio_provider_id) {
        return collect_model_ids(engine::online::fishaudio_tts_model_ids);
    }

    return collect_model_ids(engine::online::dashscope_tts_model_ids);
}

std::vector<std::string> mt_model_ids(int provider_index) {
    if (provider_index >= 0 &&
        static_cast<std::size_t>(provider_index) < std::size(mt_provider_ids) &&
        mt_provider_ids.at(static_cast<std::size_t>(provider_index)) ==
            engine::online::tokenhub_provider_id) {
        return collect_model_ids(engine::online::tokenhub_mt_model_ids);
    }

    return collect_model_ids(engine::online::dashscope_mt_model_ids);
}

std::vector<std::string> bots_model_ids(int provider_index) {
    const std::string_view provider =
        provider_id_at(stage::Bots, provider_index);

    if (provider == engine::online::tokenhub_provider_id) {
        return collect_model_ids(bots_tokenhub_model_ids);
    }

    if (provider == deepseek_provider_id) {
        return collect_model_ids(bots_deepseek_model_ids);
    }

    return collect_model_ids(bots_dashscope_model_ids);
}

std::vector<std::string> model_ids(stage which, int provider_index) {
    if (which == stage::Tts) {
        return tts_model_ids(provider_index);
    }

    if (which == stage::Mt) {
        return mt_model_ids(provider_index);
    }

    return bots_model_ids(provider_index);
}

int provider_index_of(stage which, std::string_view provider_id) {
    if (which == stage::Tts) {
        for (std::size_t index = 0; index < std::size(tts_provider_ids);
             ++index) {
            if (tts_provider_ids.at(index) == provider_id) {
                return static_cast<int>(index);
            }
        }

        return 0;
    }

    if (which == stage::Mt) {
        for (std::size_t index = 0; index < std::size(mt_provider_ids);
             ++index) {
            if (mt_provider_ids.at(index) == provider_id) {
                return static_cast<int>(index);
            }
        }

        return 0;
    }

    for (std::size_t index = 0; index < std::size(bots_provider_ids); ++index) {
        if (bots_provider_ids.at(index) == provider_id) {
            return static_cast<int>(index);
        }
    }

    return 0;
}

int model_index_of(stage which, int provider_index, std::string_view model_id) {
    const std::vector<std::string> models = model_ids(which, provider_index);

    for (std::size_t index = 0; index < models.size(); ++index) {
        if (models.at(index) == model_id) {
            return static_cast<int>(index);
        }
    }

    return 0;
}

std::string_view provider_id_at(stage which, int provider_index) {
    if (which == stage::Tts) {
        const int index =
            std::clamp(provider_index, 0,
                       static_cast<int>(std::size(tts_provider_ids)) - 1);

        return tts_provider_ids.at(static_cast<std::size_t>(index));
    }

    if (which == stage::Mt) {
        const int index =
            std::clamp(provider_index, 0,
                       static_cast<int>(std::size(mt_provider_ids)) - 1);

        return mt_provider_ids.at(static_cast<std::size_t>(index));
    }

    const int index = std::clamp(
        provider_index, 0, static_cast<int>(std::size(bots_provider_ids)) - 1);

    return bots_provider_ids.at(static_cast<std::size_t>(index));
}

std::string model_id_at(stage which, model_choice choice) {
    const std::vector<std::string> models = model_ids(which, choice.provider);

    if (models.empty()) {
        return {};
    }

    const int index =
        std::clamp(choice.model, 0, static_cast<int>(models.size()) - 1);

    return models.at(static_cast<std::size_t>(index));
}
} // namespace manotete::game::ui::online_config_fields
