#include "manotete/game/net/session_load.h"

#include <cstddef>
#include <exception>
#include <memory>
#include <string>
#include <string_view>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_load_character.h"
#include "manotete/game/net/session_load_map.h"
#include "manotete/game/net/session_load_owned.h"

namespace manotete::game::net {
struct session_load::impl {
    session *owner;
    session_load_owned owned;
    session_load_map map;
    session_load_character character;

    explicit impl(session &session_ref)
        : owner(&session_ref), owned(session_ref), map(session_ref),
          character(session_ref) {}
};

session_load::session_load(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_load::~session_load() = default;

void session_load::preload_map() { impl_->map.preload_map(); }

void session_load::preload_character(session_player &player) {
    impl_->character.preload_character(player);
}

[[nodiscard]] owned_resource *
session_load::owned_add(engine::core::const_byte_span hash,
                        std::string_view rel, std::string_view path,
                        resource_kind kind, std::uint32_t owner) {
    return impl_->owned.owned_add(hash, rel, path, kind, owner);
}

[[nodiscard]] const owned_resource *
session_load::owned_find_hash(engine::core::const_byte_span hash) const {
    return impl_->owned.owned_find_hash(hash);
}

[[nodiscard]] const owned_resource *
session_load::owned_find_rel(std::string_view rel) const {
    return impl_->owned.owned_find_rel(rel);
}

void session_load::release_character(session_player &player) {
    impl_->owned.release_character(player);
}

void session_load::load_map_scene(const json &item) {
    impl_->map.load_map_scene(item);
}

void session_load::load_map_scenes(const json &root) {
    impl_->map.load_map_scenes(root);
}

void session_load::load_map_music(const json &item) {
    impl_->map.load_map_music(item);
}

void session_load::load_map_musics(const json &root) {
    impl_->map.load_map_musics(root);
}

void session_load::resolve_pending_music_paths() {
    impl_->map.resolve_pending_music_paths();
}

[[nodiscard]] bool session_load::map_load() { return impl_->map.map_load(); }

void session_load::apply_character_json(session_player &player,
                                        const character_json &parsed) {
    impl_->character.apply_character_json(player, parsed);
}

void session_load::apply_parsed_presets(const session_player &player,
                                        const character_json &parsed,
                                        session_character &character_data) {
    impl_->character.apply_parsed_presets(player, parsed, character_data);
}

void session_load::apply_parsed_expressions(
    const session_player &player, const character_json &parsed,
    session_character &character_data) const {
    impl_->character.apply_parsed_expressions(player, parsed, character_data);
}

[[nodiscard]] bool session_load::character_load(session_player &player) {
    return impl_->character.character_load(player);
}

void session_load::resolve_character(session_player &player) {
    impl_->character.resolve_character(player);
}

void session_load::refresh_runtime() {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    if (!ctx.room->map_loaded && impl_->map.map_load()) {
        impl_->map.preload_map();
    }

    impl_->map.resolve_pending_music_paths();

    for (session_player &player : ctx.room->players) {
        if (player.character.loaded &&
            player.character.id == wire_text(player.info.character_id)) {
            impl_->character.resolve_character(player);
            continue;
        }

        if (impl_->character.character_load(player)) {
            impl_->character.preload_character(player);
        }
    }
}

void session_load::run_load_task() {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    if (ctx.load_task == 0) {
        [[maybe_unused]] const bool loaded = impl_->map.map_load();
        impl_->map.preload_map();
    } else {
        const std::size_t index = static_cast<std::size_t>(ctx.load_task) - 1;

        if (index < ctx.room->players.size()) {
            session_player &player = ctx.room->players.at(index);

            const std::string id{wire_text(player.info.character_id)};

            if (impl_->character.character_load(player)) {
                impl_->character.preload_character(player);
            } else if (!id.empty()) {
                engine::core::log_error(engine::i18n::key::logCharacterMissing,
                                        id.c_str());
            }
        }
    }

    ++ctx.load_task;
}
} // namespace manotete::game::net
