#include "mano/game/ui/online_config_fields.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace mano::game::ui::online_config_fields {

std::vector<std::string> tts_model_ids(int provider_index) {
    std::vector<std::string> models;

    if (provider_id_at(stage::Tts, provider_index) ==
        engine::online::fishaudio_provider_id) {
        for (const std::string_view id :
             engine::online::fishaudio_tts_model_ids) {
            models.emplace_back(id);
        }
    } else {
        for (const std::string_view id :
             engine::online::dashscope_tts_model_ids) {
            models.emplace_back(id);
        }
    }

    return models;
}

std::vector<std::string> mt_model_ids(int provider_index) {
    std::vector<std::string> models;

    if (provider_index >= 0 &&
        static_cast<std::size_t>(provider_index) < std::size(mt_provider_ids) &&
        mt_provider_ids[static_cast<std::size_t>(provider_index)] ==
            engine::online::tokenhub_provider_id) {
        for (const std::string_view id :
             engine::online::tokenhub_mt_model_ids) {
            models.emplace_back(id);
        }
    } else {
        for (const std::string_view id :
             engine::online::dashscope_mt_model_ids) {
            models.emplace_back(id);
        }
    }

    return models;
}

int provider_index_of(stage which, std::string_view provider_id) {
    if (which == stage::Tts) {
        for (std::size_t index = 0; index < std::size(tts_provider_ids);
             ++index) {
            if (tts_provider_ids[index] == provider_id) {
                return static_cast<int>(index);
            }
        }

        return 0;
    }

    for (std::size_t index = 0; index < std::size(mt_provider_ids); ++index) {
        if (mt_provider_ids[index] == provider_id) {
            return static_cast<int>(index);
        }
    }

    return 0;
}

int model_index_of(stage which, int provider_index, std::string_view model_id) {
    const std::vector<std::string> models = which == stage::Tts
                                                ? tts_model_ids(provider_index)
                                                : mt_model_ids(provider_index);

    for (std::size_t index = 0; index < models.size(); ++index) {
        if (models[index] == model_id) {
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

        return tts_provider_ids[static_cast<std::size_t>(index)];
    }

    const int index = std::clamp(
        provider_index, 0, static_cast<int>(std::size(mt_provider_ids)) - 1);

    return mt_provider_ids[static_cast<std::size_t>(index)];
}

std::string model_id_at(stage which, int provider_index, int model_index) {
    const std::vector<std::string> models = which == stage::Tts
                                                ? tts_model_ids(provider_index)
                                                : mt_model_ids(provider_index);

    if (models.empty()) {
        return {};
    }

    const int index =
        std::clamp(model_index, 0, static_cast<int>(models.size()) - 1);

    return models[static_cast<std::size_t>(index)];
}

} // namespace mano::game::ui::online_config_fields
