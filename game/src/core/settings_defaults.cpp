#include "manotete/game/core/settings_defaults.h"

#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/json_fields.h"

namespace manotete::game::core::detail {
namespace {
using json = nlohmann::ordered_json;
using fields = data::json_field_reader;

using engine::online::dashscope_mt_model_id;
using engine::online::dashscope_provider_id;
using engine::online::dashscope_tts_model_id;
using engine::online::deepseek_provider_id;
using engine::online::fishaudio_provider_id;
using engine::online::fishaudio_tts_model_id;
using engine::online::tokenhub_mt_model_id;
using engine::online::tokenhub_provider_id;

namespace i18n = engine::i18n;

/// The chat model each provider falls back to while none is stored. The
/// dropdown tables live in the game UI, so settings pin only each
/// provider's first chat model.
constexpr std::string_view dashscope_bots_model_id = "qwen3.8-flash";

constexpr std::string_view tokenhub_bots_model_id = "hy4-flash";
constexpr std::string_view deepseek_bots_model_id = "deepseek-flash";
} // namespace

void settings_defaults::reset_unknown_provider(
    std::string &provider, std::span<const std::string_view> allowed,
    provider_reset reset) {
    if (provider.empty() ||
        std::ranges::find(allowed, std::string_view{provider}) !=
            allowed.end()) {
        return;
    }

    const std::string detail = std::string(reset.field) + ": " + provider;

    engine::core::log_warning(i18n::key::logUnexpectedError, detail.c_str());

    provider.assign(reset.fallback);
}

void settings_defaults::fill_online_defaults(settings &target) {
    if (target.online_tts_provider.empty()) {
        target.online_tts_provider = dashscope_provider_id;
    }

    if (target.online_tts_model.empty()) {
        target.online_tts_model =
            target.online_tts_provider == fishaudio_provider_id
                ? fishaudio_tts_model_id
                : dashscope_tts_model_id;
    }

    if (target.online_mt_provider.empty()) {
        target.online_mt_provider = dashscope_provider_id;
    }

    if (target.online_mt_model.empty()) {
        target.online_mt_model =
            target.online_mt_provider == tokenhub_provider_id
                ? tokenhub_mt_model_id
                : dashscope_mt_model_id;
    }

    if (target.bots_provider.empty()) {
        target.bots_provider = dashscope_provider_id;
    }

    if (target.bots_model.empty()) {
        if (target.bots_provider == tokenhub_provider_id) {
            target.bots_model = tokenhub_bots_model_id;
        } else if (target.bots_provider == deepseek_provider_id) {
            target.bots_model = deepseek_bots_model_id;
        } else {
            target.bots_model = dashscope_bots_model_id;
        }
    }
}

void settings_defaults::load_number(const json &root, std::string_view key,
                                    int &target) {
    static_cast<void>(fields::read_int(root, key, target));
}

void settings_defaults::load_number(const json &root, std::string_view key,
                                    float &target) {
    static_cast<void>(fields::read_number(root, key, target));
}

void settings_defaults::load_flag(const json &root, std::string_view key,
                                  bool &target) {
    static_cast<void>(fields::read_boolean(root, key, target));
}

void settings_defaults::load_text(const json &root, std::string_view key,
                                  std::string &target) {
    static_cast<void>(fields::read_string(root, key, target));
}

void settings_defaults::load_lobby_roles(const json &root, settings &target) {
    const auto it = root.find("lobby_roles");

    if (it == root.end() || !it->is_array()) {
        return;
    }

    target.lobby_roles.clear();

    for (const json &item : *it) {
        if (!item.is_object()) {
            continue;
        }

        lobby_role entry;

        if (!fields::read_string(item, "character_id", entry.character_id) ||
            entry.character_id.empty()) {
            continue;
        }

        static_cast<void>(fields::read_boolean(item, "unique", entry.unique));

        target.lobby_roles.push_back(std::move(entry));
    }
}

void settings_defaults::load_lobby_servers(const json &root, settings &target) {
    const auto it = root.find("lobby_servers");

    if (it == root.end()) {
        return;
    }

    target.lobby_servers.clear();

    if (!it->is_array()) {
        return;
    }

    for (const json &item : *it) {
        if (target.lobby_servers.size() >= lobby_server_limit) {
            break;
        }

        if (!item.is_object()) {
            continue;
        }

        const auto address = item.find("address");

        if (address == item.end() || !address->is_string()) {
            continue;
        }

        const std::string value = address->get<std::string>();

        if (value.empty()) {
            continue;
        }

        lobby_server entry;
        entry.address = value;
        static_cast<void>(fields::read_string(item, "name", entry.name));

        target.lobby_servers.push_back(std::move(entry));
    }
}
} // namespace manotete::game::core::detail
