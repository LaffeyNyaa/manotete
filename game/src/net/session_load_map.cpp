#include "manotete/game/net/session_load_map.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
using fields = data::json_field_reader;

struct session_load_map::impl {
    session *owner;

    explicit impl(session &session_ref) : owner(&session_ref) {}
};

session_load_map::session_load_map(session &session_ref)
    : impl_(std::make_unique<impl>(session_ref)) {}

session_load_map::~session_load_map() = default;

void session_load_map::preload_map() {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    if (ctx.game->assets() == nullptr) {
        return;
    }

    if (!ctx.room->map.thumbnail.empty()) {
        ctx.game->assets()->prefetch(ctx.room->map.thumbnail);
    }

    for (const session_scene &scene_data : ctx.room->map.scenes) {
        if (!scene_data.image.empty()) {
            ctx.game->assets()->prefetch(scene_data.image);
        }
    }
}

void session_load_map::load_map_scene(const json &item) {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    session_scene target;

    fields::read_string(item, "name", target.name);

    std::string image;

    fields::read_string(item, "image", image);

    if (!image.empty()) {
        target.image = session_.resource_path(0, image);
    }

    if (const auto position = item.find("position"); position != item.end() &&
                                                     position->is_array() &&
                                                     position->size() == 3) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const json &value = (*position).at(axis);

            if (value.is_number()) {
                target.position.at(axis) =
                    static_cast<float>(value.get<double>());
            }
        }
    }

    float yaw = 0.0F;

    fields::read_number(item, "yaw", yaw);
    target.yaw = yaw;

    fields::read_boolean(item, "indoor_echo", target.indoor_echo);

    if (const auto adjacent = item.find("adjacent");
        adjacent != item.end() && adjacent->is_array()) {
        for (const json &value : *adjacent) {
            if (value.is_number()) {
                target.adjacent.push_back(value.get<int>());
            }
        }
    }

    fields::read_string(item, "music_id", target.music_id);

    ctx.room->map.scenes.push_back(std::move(target));
}

void session_load_map::load_map_scenes(const json &root) {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    const auto scenes = root.find("scenes");

    if (scenes == root.end() || !scenes->is_array()) {
        return;
    }

    ctx.room->map.scenes.reserve(scenes->size());

    for (const json &item : *scenes) {
        if (item.is_object()) {
            load_map_scene(item);
        }
    }
}

/// One music document: only tracks carrying both an id and a path enter the
/// table, and the gain is clamped on read exactly as the editor clamps it.
/// @param item Single element of the caller's collection, borrowed for the
/// call.
/// @throws std::bad_alloc when allocating, formatting or logging.
void session_load_map::load_map_music(const json &item) {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    const std::string id = fields::text_or(item, "id");
    const std::string rel = fields::text_or(item, "rel");

    if (id.empty() || rel.empty()) {
        return;
    }

    session_music music;
    music.id = id;
    music.rel = rel;
    music.path = session_.resource_path(0, rel);

    fields::read_string(item, "name", music.name);

    float gain = music.gain;

    fields::read_number(item, "gain", gain);
    music.gain = SDL_clamp(gain, 0.0F, 16.0F);

    fields::read_boolean(item, "global", music.global);

    ctx.room->map.musics.push_back(std::move(music));
}

void session_load_map::load_map_musics(const json &root) {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    const auto musics = root.find("musics");

    if (musics == root.end() || !musics->is_array()) {
        return;
    }

    ctx.room->map.musics.reserve(musics->size());

    for (const json &item : *musics) {
        if (item.is_object()) {
            load_map_music(item);
        }
    }
}

/// Resolves tracks whose resource was not published when the map loaded. A
/// host and a joining client both load the map before every catalog entry has
/// arrived, so a one-shot resolution at load time leaves those tracks silent
/// forever; re-resolving only empty paths is cheap and leaves live tracks be.
void session_load_map::resolve_pending_music_paths() {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    for (session_music &music : ctx.room->map.musics) {
        if (music.path.empty() && !music.rel.empty()) {
            music.path = session_.resource_path(0, music.rel);
        }
    }
}

bool session_load_map::map_load() {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    if (ctx.room->map_loaded) {
        return true;
    }

    const std::string rel = map_json_rel(ctx.room->map_id);

    const resource_entry *entry = ctx.resources->find_rel(0, rel);

    if (entry == nullptr || !entry->available) {
        return false;
    }

    std::string text;

    try {
        text = engine::platform::file::file_io::read_text(entry->path);
    } catch (const std::exception &) {
        return false;
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded()) {
        return false;
    }

    ctx.room->map = session_map{};
    ctx.room->map.id = ctx.room->map_id;
    ctx.room->map.name = ctx.room->map_name;
    ctx.room->map.spawn_scene = std::nullopt;

    fields::read_string(root, "name", ctx.room->map.name);

    // -1 is the wire and old-save contract value for "no spawn scene".
    std::int32_t spawn_scene = data::no_spawn_scene_value;

    fields::read_numeric_int(root, "spawn_scene", spawn_scene);

    if (spawn_scene >= 0) {
        ctx.room->map.spawn_scene = spawn_scene;
    }

    std::string thumbnail;

    fields::read_string(root, "thumbnail", thumbnail);

    if (!thumbnail.empty()) {
        ctx.room->map.thumbnail = session_.resource_path(0, thumbnail);
    }

    if (ctx.room->map.thumbnail.empty()) {
        ctx.room->map.thumbnail = ctx.thumbnail_path;
    }

    load_map_scenes(root);
    load_map_musics(root);

    ctx.room->map_loaded = !ctx.room->map.scenes.empty();

    return ctx.room->map_loaded;
}
} // namespace manotete::game::net
