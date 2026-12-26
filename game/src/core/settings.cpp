#include "manotete/game/core/settings.h"

#include <array>
#include <filesystem>
#include <iterator>
#include <ranges>
#include <string>
#include <system_error>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/settings_defaults.h"

#include "locales_embedded.h"

namespace manotete::game::core {
namespace {
using detail::settings_defaults;

using json = nlohmann::ordered_json;

using engine::online::dashscope_provider_id;
using engine::online::deepseek_provider_id;
using engine::online::fishaudio_provider_id;
using engine::online::tokenhub_provider_id;

namespace i18n = engine::i18n;

constexpr std::array tts_provider_ids = std::to_array<std::string_view>(
    {dashscope_provider_id, fishaudio_provider_id});

constexpr std::array mt_provider_ids = std::to_array<std::string_view>(
    {dashscope_provider_id, tokenhub_provider_id});

constexpr std::array bots_provider_ids = std::to_array<std::string_view>(
    {dashscope_provider_id, tokenhub_provider_id, deepseek_provider_id});
} // namespace

settings defaults() {
    settings result;
    result.language = i18n::locale::detect();
    i18n::locale::set_language(result.language);
    result.nickname = std::string{i18n::tr(i18n::key::defaultNickname)};
    detail::settings_defaults::fill_online_defaults(result);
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

    settings_defaults::load_number(root, "display_mode", target.display_mode);
    settings_defaults::load_number(root, "music_volume", target.music_volume);
    settings_defaults::load_number(root, "voice_volume", target.voice_volume);
    settings_defaults::load_text(root, "nickname", target.nickname);
    settings_defaults::load_flag(root, "show_fps", target.show_fps);
    settings_defaults::load_text(root, "language", target.language);

    settings_defaults::load_flag(root, "voice_synthesis",
                                 target.voice_synthesis);

    settings_defaults::load_flag(root, "voice_translation",
                                 target.voice_translation);

    settings_defaults::load_text(root, "lobby_room_name",
                                 target.lobby_room_name);

    settings_defaults::load_number(root, "lobby_capacity",
                                   target.lobby_capacity);

    settings_defaults::load_text(root, "lobby_admin_password",
                                 target.lobby_admin_password);

    settings_defaults::load_number(root, "lobby_port", target.lobby_port);

    settings_defaults::load_text(root, "lobby_character_id",
                                 target.lobby_character_id);

    settings_defaults::load_flag(root, "lobby_host_roles",
                                 target.lobby_host_roles);

    settings_defaults::load_flag(root, "online_mt", target.online_mt);

    settings_defaults::load_text(root, "online_tts_provider",
                                 target.online_tts_provider);

    settings_defaults::load_text(root, "online_tts_model",
                                 target.online_tts_model);

    settings_defaults::load_text(root, "online_tts_key", target.online_tts_key);

    settings_defaults::load_text(root, "online_mt_provider",
                                 target.online_mt_provider);

    settings_defaults::load_text(root, "online_mt_model",
                                 target.online_mt_model);

    settings_defaults::load_text(root, "online_mt_key", target.online_mt_key);
    settings_defaults::load_flag(root, "bots", target.bots);
    settings_defaults::load_text(root, "bots_provider", target.bots_provider);
    settings_defaults::load_text(root, "bots_model", target.bots_model);
    settings_defaults::load_text(root, "bots_key", target.bots_key);
    settings_defaults::load_lobby_roles(root, target);
    settings_defaults::load_lobby_servers(root, target);

    settings_defaults::reset_unknown_provider(
        target.online_tts_provider, tts_provider_ids,
        {.field = "online_tts_provider", .fallback = dashscope_provider_id});

    settings_defaults::reset_unknown_provider(
        target.online_mt_provider, mt_provider_ids,
        {.field = "online_mt_provider", .fallback = dashscope_provider_id});

    settings_defaults::reset_unknown_provider(
        target.bots_provider, bots_provider_ids,
        {.field = "bots_provider", .fallback = dashscope_provider_id});

    settings_defaults::fill_online_defaults(target);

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
        settings_io::restrict_permissions(path);
        return true;
    } catch (const nlohmann::json::exception &) {
        return false;
    } catch (const std::runtime_error &) {
        return false;
    }
}

void settings_io::restrict_permissions(const std::string &path) {
#ifndef _WIN32
    std::error_code error;

    std::filesystem::permissions(
        engine::platform::file::file_io::native_path(path),
        std::filesystem::perms::owner_read |
            std::filesystem::perms::owner_write,
        std::filesystem::perm_options::replace, error);

    if (error) {
        engine::core::log_warning(engine::i18n::key::logFileWriteFailed,
                                  path.c_str(), error.message());
    }
#else
    static_cast<void>(path);
#endif
}
} // namespace manotete::game::core
