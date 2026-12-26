#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <iterator>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_character_parser.h"
#include "manotete/game/net/bot_publish_hasher.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_internal.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
bool server_state::catalog_rel_available(std::uint32_t owner,
                                         std::string_view rel) {
    const server_catalog_entry *entry = catalog_find(owner, rel);

    if (entry == nullptr) {
        return false;
    }

    server_resource *resource =
        resource_find(std::as_bytes(std::span(entry->hash)));

    if (resource == nullptr) {
        return false;
    }

    if (!resource->available) {
        resource->check_delay_ms = server_resource_check_interval_ms;
        resource->check_ticks = 0;
    }

    return resource->available;
}

std::string_view server_state::catalog_resource_path(std::uint32_t owner,
                                                     std::string_view rel) {
    if (rel.empty()) {
        return {};
    }

    const server_catalog_entry *entry = catalog_find(owner, rel);

    if (entry == nullptr) {
        return {};
    }

    server_resource *resource =
        resource_find(std::as_bytes(std::span(entry->hash)));

    if (resource == nullptr) {
        return {};
    }

    if (!resource->available) {
        resource->check_delay_ms = server_resource_check_interval_ms;
        resource->check_ticks = 0;
        return {};
    }

    return std::string_view{resource->path};
}

void server_bot_ops::bot_refresh_identity(server_bot &bot) {
    wire_copy(bot.info.character_id, bot.character_id);

    wire_copy(bot.info.character_name, bot.character_name);

    bot.info.color.at(0) = bot.color.at(0);
    bot.info.color.at(1) = bot.color.at(1);
    bot.info.color.at(2) = bot.color.at(2);

    wire_copy(bot.info.nickname, bot_display_name(bot));
}

server_role *server_state::bot_held_role(const server_bot &bot) {
    if (!bot.role_index.has_value() || *bot.role_index >= roles().size()) {
        return nullptr;
    }

    server_role &role = roles().at(*bot.role_index);

    return role.holder == bot.player_id ? &role : nullptr;
}

void server_state::bot_resolve_media_paths(server_bot &bot) {
    if (bot_media_needs_resolve(bot.character.voice, bot.character.voice_rel)) {
        bot.character.voice =
            catalog_resource_path(bot.resource_peer, bot.character.voice_rel);
    }

    for (play::preset &preset : bot.character.presets) {
        if (bot_media_needs_resolve(preset.voice, preset.voice_rel)) {
            preset.voice =
                catalog_resource_path(bot.resource_peer, preset.voice_rel);
        }
    }
}

void server_state::bot_take_role(server_bot &bot, server_role &role) {
    if (!role.unique) {
        return;
    }

    role.holder = bot.player_id;

    for (server_peer &other : peers()) {
        if (other.info.stand == role.virtual_id) {
            other.info.stand = bot.player_id;
        }
    }

    for (const server_history_line &line : role.history) {
        bot_push_entry(bot, bot_entry_kind::Heard,
                       {.speaker = line.name, .text = line.text});
    }

    roles_broadcast();
}

std::vector<bot_publish_file>
server_state::collect_publish_files(std::string_view character_id) {
    std::vector<bot_publish_file> files;

    auto append = [this, &files](resource_kind kind, std::string_view rel) {
        bot_publish_file file;
        file.kind = kind;
        file.rel.assign(rel);
        file.path = owner()->context().game->data()->path(file.rel);

        // A path that resolves to nothing means the document pointed outside
        // the library; offering it would hash a file this machine never owned.
        if (file.path.empty()) {
            return;
        }

        files.push_back(std::move(file));
    };

    const std::vector<data::character> &characters =
        owner()->context().game->data()->characters();

    const auto found = std::ranges::find_if(
        characters, [character_id](const data::character &candidate) {
            return candidate.id == character_id;
        });

    if (found == characters.end()) {
        append(resource_kind::CharacterJson, character_json_rel(character_id));
        return files;
    }

    for (const manifest_file &file : character_manifest(*found)) {
        append(file.kind, file.rel);
    }

    return files;
}

void server_state::bot_publish_character(std::string_view character_id) {
    server_state *room = &*this;

    if (!owner()->context().hashes->submit({
            .work =
                [room, files = collect_publish_files(character_id)]() mutable {
                    bot_publish_batch batch;
                    batch.files = std::move(files);

                    detail::bot_publish_hasher::hash(batch.files);

                    const std::scoped_lock lock(room->bot_publish_mutex());
                    room->bot_publish_done().push_back(std::move(batch));
                },
            .discard = {},
        })) {
        return;
    }
}

void server_state::collect_bot_publishes() {
    std::deque<bot_publish_batch> done;

    {
        const std::scoped_lock lock(bot_publish_mutex());
        done.swap(bot_publish_done());
    }

    for (bot_publish_batch &batch : done) {
        bool root_ok = true;

        for (const bot_publish_file &file : batch.files) {
            if (!root_ok) {
                break;
            }

            const bool registered =
                file.ok &&
                register_local_offer(
                    *owner(), file.kind, file.rel, file.path, file.size,
                    std::as_bytes(std::span(file.digest)), false);

            if (file.kind == resource_kind::CharacterJson && !registered) {
                root_ok = false;
            }
        }
    }
}

bool server_state::bot_enter(server_bot &bot) {
    const std::string rel = character_json_rel(bot.character_id);

    const server_catalog_entry *json_entry =
        catalog_find(bot.resource_peer, rel);

    if (!catalog_rel_available(bot.resource_peer, rel)) {
        return false;
    }

    bot_character_data *parsed = nullptr;

    if (bot.parsed_valid && bot.parsed_hash == json_entry->hash) {
        parsed = &bot.parsed;
    } else {
        const server_resource *json_resource =
            resource_find(std::as_bytes(std::span(json_entry->hash)));

        if (json_resource == nullptr) {
            return false;
        }

        std::string text;

        try {
            text =
                engine::platform::file::file_io::read_text(json_resource->path);
        } catch (const std::exception &) {
            return false;
        }

        bot_character_data fresh;

        if (!detail::bot_character_parser::parse(fresh, text)) {
            return false;
        }

        bot.parsed = std::move(fresh);
        bot.parsed_hash = json_entry->hash;
        bot.parsed_valid = true;
        parsed = &bot.parsed;
    }

    const bool sprites_available = std::ranges::all_of(
        parsed->sprite_rels, [this, &bot](std::string_view sprite_rel) {
            return catalog_rel_available(bot.resource_peer, sprite_rel);
        });

    if (!sprites_available) {
        return false;
    }

    if (!parsed->character.voice_rel.empty() &&
        !catalog_rel_available(bot.resource_peer,
                               parsed->character.voice_rel)) {
        return false;
    }

    if (!parsed->character.name.empty()) {
        bot.character_name = parsed->character.name;
    }

    bot.color = parsed->character.color;
    bot.persona = parsed->persona;

    if (const data::map *map_data = server_map(); map_data != nullptr) {
        bot.background = map_data->background;
    }

    bot.expressions.clear();

    std::ranges::transform(parsed->character.expressions,
                           std::back_inserter(bot.expressions),
                           [](const play::expression &expression_data) {
                               return expression_data.name;
                           });

    bot.character = parsed->character;
    bot.parsed = bot_character_data{};
    bot.parsed_valid = false;

    bot.character.id = bot.character_id;

    bot.character.voice =
        catalog_resource_path(bot.resource_peer, bot.character.voice_rel);

    // A preset keeps its recorded voice only where the room can really read
    // the file: an unresolvable one leaves the preset unvoiced, and the line
    // then goes through the same synthesis path a preset that never had a
    // recording uses. A missing preset file is no reason to keep the bot out of
    // the room forever, and marking a voice the room cannot stream would only
    // hand the listener silence.
    for (play::preset &preset : bot.character.presets) {
        preset.voice =
            catalog_resource_path(bot.resource_peer, preset.voice_rel);
    }

    server_bot_ops::bot_refresh_identity(bot);

    server_role *role = bot_held_role(bot);

    bot.status = bot_status::Joined;
    bot.info.joined = 1;
    bot.info.in_game = 1;
    bot.info.synced = 1;
    bot.info.stand = 0;
    bot.info.expression = role != nullptr ? role->info.expression : 0;

    bot.info.scene =
        role != nullptr && role->unique ? role->info.scene : spawn_scene();

    if (role != nullptr) {
        bot_mirror_role(bot);
    }

    broadcast_room();
    bot_announce(bot);
    server_bot_ops::bot_brain_prepare(bot);
    bot_observe_join(bot.character_name, bot.player_id);

    return true;
}
} // namespace manotete::game::net
