#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {
/// The script with one display name in the host's library, or nullptr.
const data::script_document *library_script(const server_state &state,
                                            std::string_view name) {
    if (state.owner == nullptr || state.owner->game == nullptr ||
        state.owner->game->data == nullptr) {
        return nullptr;
    }

    for (const data::script_document &script :
         state.owner->game->data->scripts()) {
        if (script.name == name) {
            return &script;
        }
    }

    return nullptr;
}

/// The character with one id in the given store, or nullptr.
const data::character *store_character(const data::store &store,
                                       std::string_view id) {
    for (const data::character &character_data : store.characters()) {
        if (character_data.id == id) {
            return &character_data;
        }
    }

    return nullptr;
}

/// The map one script binds its scenes to, or nullptr when that store does not
/// hold it. A script without a map still plays as text on a black stage.
const data::map *store_map(const data::store &store, std::string_view map_id) {
    if (map_id.empty()) {
        return nullptr;
    }

    for (const data::map &map_data : store.maps()) {
        if (map_data.id == map_id) {
            return &map_data;
        }
    }

    return nullptr;
}

/// Appends one file the room must publish for a script, skipping a rel two
/// lines share so a sprite transfers once.
void append_file(std::vector<script_publish_file> &files,
                 std::unordered_set<std::string> &seen, resource_kind kind,
                 std::string_view rel) {
    if (rel.empty() || !seen.insert(std::string(rel)).second) {
        return;
    }

    script_publish_file file;
    file.kind = kind;
    file.rel.assign(rel);
    files.push_back(std::move(file));
}

/// Appends the sprite of the expression one actor stands in; an actor whose
/// character the store lacks contributes nothing.
void append_actor_sprite(const data::store &store,
                         std::vector<script_publish_file> &files,
                         std::unordered_set<std::string> &seen,
                         const data::script_actor &actor) {
    const data::character *owner = store_character(store, actor.character_id);

    if (owner == nullptr) {
        return;
    }

    for (const data::expression &expression_data : owner->expressions) {
        if (expression_data.name == actor.expression ||
            expression_data.sprite == actor.expression) {
            append_file(files, seen, resource_kind::CharacterSprite,
                        expression_data.sprite);

            break;
        }
    }
}

/// Appends what one script line carries: its recorded voice, if ready, and the
/// sprites of every actor standing in it.
void append_script_line_files(const data::store &store,
                              std::vector<script_publish_file> &files,
                              std::unordered_set<std::string> &seen,
                              const data::script_line &line) {
    if (line.voice_ready) {
        append_file(files, seen, resource_kind::ScriptVoice, line.voice);
    }

    for (const data::script_actor &actor : line.actors) {
        append_actor_sprite(store, files, seen, actor);
    }
}

server_script *held_script(server_state &state, std::string_view name) {
    for (server_script &script : state.scripts) {
        if (script.name == name) {
            return &script;
        }
    }

    return nullptr;
}
} // namespace

namespace server_detail {
/// Every file a script needs on the clients: the document itself, the images
/// of its bound map's scenes, the music tracks its lines name, the sprites of
/// the actors it stands and the recorded voices it carries. Character JSON and
/// its voice sample stay behind, because the host resolves the name, the color
/// and the synthesis voice of every line itself.
std::vector<script_publish_file>
script_asset_files(const data::store &store,
                   const data::script_document &script) {
    std::vector<script_publish_file> files;
    std::unordered_set<std::string> seen;

    append_file(files, seen, resource_kind::ScriptJson,
                script_json_rel(script.id));

    const data::map *bound_map = store_map(store, script.map_id);

    if (bound_map != nullptr) {
        for (const data::scene &scene_data : bound_map->scenes) {
            append_file(files, seen, resource_kind::MapScene, scene_data.image);
        }

        for (const data::music_track &music : bound_map->musics) {
            append_file(files, seen, resource_kind::MapMusic, music.rel);
        }
    }

    for (const data::script_scene_entry &entry : script.scenes) {
        for (const data::script_line &line : entry.lines) {
            append_script_line_files(store, files, seen, line);
        }
    }

    for (script_publish_file &file : files) {
        file.path = store.path(file.rel);
    }

    return files;
}

bool script_add(server_state &state, std::string_view name) {
    if (name.empty() || held_script(state, name) != nullptr) {
        return false;
    }

    const data::script_document *script = library_script(state, name);

    if (script == nullptr) {
        return false;
    }

    server_script entry;
    entry.name = script->name;
    entry.script_id = script->id;
    entry.scenes = static_cast<std::uint32_t>(script->scenes.size());

    entry.lines = static_cast<std::uint32_t>(std::accumulate(
        script->scenes.begin(), script->scenes.end(), std::size_t{0},
        [](std::size_t total, const data::script_scene_entry &scene_entry) {
            return total + scene_entry.lines.size();
        }));

    if (entry.lines == 0) {
        return false;
    }

    std::vector<script_publish_file> files =
        script_asset_files(*state.owner->game->data, *script);

    if (files.empty()) {
        return false;
    }

    entry.pending = static_cast<std::uint32_t>(files.size());
    entry.generation = ++state.script_generation;

    const std::uint32_t generation = entry.generation;

    state.scripts.push_back(std::move(entry));

    server_state *room = &state;

    // The task pool copies and destroys a submitted closure on a worker
    // where nothing may throw, so the batch travels as shared storage:
    // neither the script's name nor the file vector may live inside the
    // closure itself.
    auto batch = std::make_shared<script_publish_batch>();

    batch->name = script->name;
    batch->generation = generation;
    batch->files = std::move(files);

    if (state.owner->hashes == nullptr ||
        !state.owner->hashes->submit({
            .work =
                [room, batch] {
                    // The worker thread has no caller to unwind into, so
                    // nothing it runs may escape here; a dropped batch leaves
                    // the publish entry waiting, which the next republish
                    // replaces.
                    try {
                        bool root_ok = true;

                        for (script_publish_file &file : batch->files) {
                            if (!root_ok) {
                                break;
                            }

                            try {
                                const std::optional<std::size_t> size =
                                    engine::platform::file::size(file.path);

                                if (size && *size != 0 &&
                                    static_cast<std::uint64_t>(*size) <=
                                        max_offer_bytes) {
                                    const engine::core::sha256_digest digest =
                                        engine::core::sha256_file(file.path);

                                    std::ranges::copy(digest,
                                                      file.digest.begin());

                                    file.size =
                                        static_cast<std::uint32_t>(*size);

                                    file.ok = true;
                                }
                            } catch (const std::exception &) {
                                file.ok = false;
                            }

                            if (file.kind == resource_kind::ScriptJson &&
                                !file.ok) {
                                root_ok = false;
                            }
                        }

                        const std::scoped_lock lock(room->script_publish_mutex);

                        room->script_publish_done.push_back(std::move(*batch));
                    } catch (...) {
                        // A log call could itself throw on this worker, so
                        // the batch records its own failure instead: a zero
                        // generation names no live entry, so a half-built
                        // batch is ignored even if it still reaches the queue.
                        batch->generation = 0;
                    }
                },
            .discard = {},
        })) {
        state.scripts.pop_back();
        return false;
    }

    return true;
}

void script_remove(server_state &state, std::string_view name) {
    server_script *script = held_script(state, name);

    if (script == nullptr) {
        return;
    }

    if (state.script_playback.active && state.script_playback.name == name) {
        script_stop(state, false);
    }

    // The catalog keeps the entries of a removed script: a peer that already
    // downloaded them may still hold a transfer, and the best a removal can
    // promise is that the room no longer plays it.
    std::erase_if(state.scripts, [name](const server_script &held) {
        return held.name == name;
    });
}

void collect_script_publishes(server_state &state) {
    collect_script_snapshots(state);

    std::deque<script_publish_batch> done;

    {
        const std::scoped_lock lock(state.script_publish_mutex);
        done.swap(state.script_publish_done);
    }

    for (script_publish_batch &batch : done) {
        server_script *script = held_script(state, batch.name);

        // A batch whose entry is gone, or whose entry a later add replaced,
        // belongs to a script the room no longer holds and registers
        // nowhere.
        if (script == nullptr || script->generation != batch.generation) {
            continue;
        }

        bool published = true;

        try {
            for (const script_publish_file &file : batch.files) {
                const bool registered =
                    file.ok &&
                    register_local_offer(
                        *state.owner, state, file.kind, file.rel, file.path,
                        file.size, std::as_bytes(std::span(file.digest)), true);

                if (!registered) {
                    published = false;
                    break;
                }
            }
        } catch (...) {
            // The registering pass runs on the main thread, so a throw here
            // would either leave the script unpublishable or escape into the
            // frame loop; the room drops it like any other failed file.
            published = false;
        }

        if (!published) {
            engine::core::log_warning(engine::i18n::key::logScriptSyncFailed,
                                      batch.name.c_str());

            std::erase_if(state.scripts, [&batch](const server_script &held) {
                return held.name == batch.name;
            });

            continue;
        }

        script->pending = 0;
        script->published = true;
        script->publish_seq = state.catalog_state_seq;
    }

    script_refresh_list(state);
}

bool script_ready(const server_state &state, const server_script &script) {
    if (!script.published || script.pending != 0) {
        return false;
    }

    if (state.owner != nullptr && state.owner->resources != nullptr &&
        state.owner->resources->missing_count() != 0) {
        return false;
    }

    return std::ranges::none_of(state.peers, [&script](
                                                 const server_peer &peer) {
        return peer.joined && (peer.missing != 0 ||
                               peer.catalog_state_seq <= script.publish_seq);
    });
}

bool scripts_ready(const server_state &state) {
    return !state.scripts.empty() &&
           std::ranges::all_of(state.scripts,
                               [&state](const server_script &script) {
                                   return script_ready(state, script);
                               });
}
} // namespace server_detail
} // namespace manotete::game::net
