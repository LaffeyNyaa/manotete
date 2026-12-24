#include "manotete/game/core/settings.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/json_fields.h"

#include "locales_embedded.h"

namespace manotete::game::core {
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

constexpr std::array tts_provider_ids = std::to_array<std::string_view>(
    {dashscope_provider_id, fishaudio_provider_id});

constexpr std::array mt_provider_ids = std::to_array<std::string_view>(
    {dashscope_provider_id, tokenhub_provider_id});

constexpr std::array bots_provider_ids = std::to_array<std::string_view>(
    {dashscope_provider_id, tokenhub_provider_id, deepseek_provider_id});

/// Names the setting a bad provider id came from and the id it falls back to.
/// One struct because both are views: swapped, the log would blame the value it
/// is about to write.
struct provider_reset {
    std::string_view field;
    std::string_view fallback;
};

struct settings_helpers {
    /// A stored provider id is only a hint: the chat endpoint throws on an
    /// unknown one, and that throw would escape from a computer player's turn,
    /// so an id nobody serves falls back to the default instead of propagating.
    /// @param provider Borrowed std::string supplied by the caller.
    /// @param allowed Borrowed UTF-8 text; must outlive the call.
    /// @param reset Borrowed provider_reset supplied by the caller.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    static void
    reset_unknown_provider(std::string &provider,
                           std::span<const std::string_view> allowed,
                           provider_reset reset) {
        if (provider.empty() ||
            std::ranges::find(allowed, std::string_view{provider}) !=
                allowed.end()) {
            return;
        }

        const std::string detail = std::string(reset.field) + ": " + provider;

        engine::core::log_warning(i18n::key::logUnexpectedError,
                                  detail.c_str());

        provider.assign(reset.fallback);
    }

    static void fill_online_defaults(settings &target) {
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

    /// Reads one optional scalar, keeping the current value when the key is
    /// missing or the stored type moved.
    /// @param root Root JSON object or directory the walk starts from.
    /// @param key Borrowed lookup or localization key; caller keeps ownership.
    /// @param target Destination selected by the current layout or request.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void load_number(const json &root, std::string_view key,
                            int &target) {
        static_cast<void>(fields::read_int(root, key, target));
    }

    static void load_number(const json &root, std::string_view key,
                            float &target) {
        static_cast<void>(fields::read_number(root, key, target));
    }

    static void load_flag(const json &root, std::string_view key,
                          bool &target) {
        static_cast<void>(fields::read_boolean(root, key, target));
    }

    static void load_text(const json &root, std::string_view key,
                          std::string &target) {
        static_cast<void>(fields::read_string(root, key, target));
    }

    static void load_lobby_roles(const json &root, settings &target) {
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

            if (!fields::read_string(item, "character_id",
                                     entry.character_id) ||
                entry.character_id.empty()) {
                continue;
            }

            static_cast<void>(
                fields::read_boolean(item, "unique", entry.unique));

            target.lobby_roles.push_back(std::move(entry));
        }
    }

    static void load_lobby_servers(const json &root, settings &target) {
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
};
} // namespace

settings defaults() {
    settings result;
    result.language = i18n::locale::detect();
    i18n::locale::set_language(result.language);
    result.nickname = std::string{i18n::tr(i18n::key::defaultNickname)};
    settings_helpers::fill_online_defaults(result);
    return result;
}

bool settings_io::load(settings &target, const std::string &path) {
    std::string text;

    try {
        text = engine::platform::file::file_io::read_text(path);
    } catch (const std::runtime_error &) {
        return false;
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded()) {
        return false;
    }

    settings_helpers::load_number(root, "display_mode", target.display_mode);
    settings_helpers::load_number(root, "music_volume", target.music_volume);
    settings_helpers::load_number(root, "voice_volume", target.voice_volume);
    settings_helpers::load_text(root, "nickname", target.nickname);
    settings_helpers::load_flag(root, "show_fps", target.show_fps);
    settings_helpers::load_text(root, "language", target.language);

    settings_helpers::load_flag(root, "voice_synthesis",
                                target.voice_synthesis);

    settings_helpers::load_flag(root, "voice_translation",
                                target.voice_translation);

    settings_helpers::load_text(root, "lobby_room_name",
                                target.lobby_room_name);

    settings_helpers::load_number(root, "lobby_capacity",
                                  target.lobby_capacity);

    settings_helpers::load_text(root, "lobby_admin_password",
                                target.lobby_admin_password);

    settings_helpers::load_number(root, "lobby_port", target.lobby_port);

    settings_helpers::load_text(root, "lobby_character_id",
                                target.lobby_character_id);

    settings_helpers::load_flag(root, "lobby_host_roles",
                                target.lobby_host_roles);

    settings_helpers::load_flag(root, "online_mt", target.online_mt);

    settings_helpers::load_text(root, "online_tts_provider",
                                target.online_tts_provider);

    settings_helpers::load_text(root, "online_tts_model",
                                target.online_tts_model);

    settings_helpers::load_text(root, "online_tts_key", target.online_tts_key);

    settings_helpers::load_text(root, "online_mt_provider",
                                target.online_mt_provider);

    settings_helpers::load_text(root, "online_mt_model",
                                target.online_mt_model);

    settings_helpers::load_text(root, "online_mt_key", target.online_mt_key);
    settings_helpers::load_flag(root, "bots", target.bots);
    settings_helpers::load_text(root, "bots_provider", target.bots_provider);
    settings_helpers::load_text(root, "bots_model", target.bots_model);
    settings_helpers::load_text(root, "bots_key", target.bots_key);
    settings_helpers::load_lobby_roles(root, target);
    settings_helpers::load_lobby_servers(root, target);

    settings_helpers::reset_unknown_provider(
        target.online_tts_provider, tts_provider_ids,
        {.field = "online_tts_provider", .fallback = dashscope_provider_id});

    settings_helpers::reset_unknown_provider(
        target.online_mt_provider, mt_provider_ids,
        {.field = "online_mt_provider", .fallback = dashscope_provider_id});

    settings_helpers::reset_unknown_provider(
        target.bots_provider, bots_provider_ids,
        {.field = "bots_provider", .fallback = dashscope_provider_id});

    settings_helpers::fill_online_defaults(target);

    return true;
}

bool settings_io::save(const settings &source, const std::string &path) {
    try {
        json root;
        root.update({{"display_mode", source.display_mode}});
        root.update({{"music_volume", source.music_volume}});
        root.update({{"voice_volume", source.voice_volume}});
        root.update({{"nickname", source.nickname}});
        root.update({{"show_fps", source.show_fps}});
        root.update({{"language", source.language}});
        root.update({{"voice_synthesis", source.voice_synthesis}});
        root.update({{"voice_translation", source.voice_translation}});
        root.update({{"lobby_room_name", source.lobby_room_name}});
        root.update({{"lobby_capacity", source.lobby_capacity}});
        root.update({{"lobby_admin_password", source.lobby_admin_password}});
        root.update({{"lobby_port", source.lobby_port}});
        root.update({{"lobby_character_id", source.lobby_character_id}});
        root.update({{"lobby_host_roles", source.lobby_host_roles}});
        root.update({{"online_mt", source.online_mt}});
        root.update({{"online_tts_provider", source.online_tts_provider}});
        root.update({{"online_tts_model", source.online_tts_model}});
        root.update({{"online_tts_key", source.online_tts_key}});
        root.update({{"online_mt_provider", source.online_mt_provider}});
        root.update({{"online_mt_model", source.online_mt_model}});
        root.update({{"online_mt_key", source.online_mt_key}});
        root.update({{"bots", source.bots}});
        root.update({{"bots_provider", source.bots_provider}});
        root.update({{"bots_model", source.bots_model}});
        root.update({{"bots_key", source.bots_key}});

        json roles = json::array();

        std::ranges::transform(source.lobby_roles, std::back_inserter(roles),
                               [](const lobby_role &entry) {
                                   json item;

                                   item.update(
                                       {{"character_id", entry.character_id}});

                                   item.update({{"unique", entry.unique}});
                                   return item;
                               });

        root.update({{"lobby_roles", roles}});

        json servers = json::array();

        const auto has_address = [](const lobby_server &entry) {
            return !entry.address.empty();
        };

        std::ranges::transform(
            source.lobby_servers | std::views::filter(has_address),
            std::back_inserter(servers), [](const lobby_server &entry) {
                json item;
                item.update({{"address", entry.address}});
                item.update({{"name", entry.name}});
                return item;
            });

        root.update({{"lobby_servers", servers}});

        engine::platform::file::file_io::write_atomic_text(path, root.dump(4));
        return true;
    } catch (const nlohmann::json::exception &) {
        return false;
    } catch (const std::runtime_error &) {
        return false;
    }
}
} // namespace manotete::game::core
