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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/script_file_collector.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
const data::script_document *
server_state::library_script(std::string_view name) {
    if (owner() == nullptr || owner()->context().game == nullptr ||
        owner()->context().game->data() == nullptr) {
        return nullptr;
    }

    for (const data::script_document &script :
         owner()->context().game->data()->scripts()) {
        if (script.name == name) {
            return &script;
        }
    }

    return nullptr;
}

server_script *server_state::held_script(std::string_view name) {
    for (server_script &script : scripts()) {
        if (script.name == name) {
            return &script;
        }
    }

    return nullptr;
}

bool server_state::script_add(std::string_view name) {
    if (name.empty() || held_script(name) != nullptr) {
        return false;
    }

    const data::script_document *script = library_script(name);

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
        detail::script_file_collector::collect(*owner()->context().game->data(),
                                               *script);

    if (files.empty()) {
        return false;
    }

    entry.pending = static_cast<std::uint32_t>(files.size());
    entry.generation = ++script_generation();

    const std::uint32_t generation = entry.generation;

    scripts().push_back(std::move(entry));

    server_state *room = &*this;

    // The task pool copies and destroys a submitted closure on a worker
    // where nothing may throw, so the batch travels as shared storage:
    // neither the script's name nor the file vector may live inside the
    // closure itself.
    auto batch = std::make_shared<script_publish_batch>();

    batch->name = script->name;
    batch->generation = generation;
    batch->files = std::move(files);

    if (owner()->context().hashes == nullptr ||
        !owner()->context().hashes->submit({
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
                                    engine::platform::file::file_io::size(
                                        file.path);

                                if (size && *size != 0 &&
                                    static_cast<std::uint64_t>(*size) <=
                                        max_offer_bytes) {
                                    const engine::core::sha256_digest digest =
                                        engine::core::sha256::sha256_file(
                                            file.path);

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

                        const std::scoped_lock lock(
                            room->script_publish_mutex());

                        room->script_publish_done().push_back(
                            std::move(*batch));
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
        scripts().pop_back();
        return false;
    }

    return true;
}

void server_state::script_remove(std::string_view name) {
    server_script *script = held_script(name);

    if (script == nullptr) {
        return;
    }

    if (script_playback().active && script_playback().name == name) {
        script_stop(false);
    }

    // The catalog keeps the entries of a removed script: a peer that already
    // downloaded them may still hold a transfer, and the best a removal can
    // promise is that the room no longer plays it.
    std::erase_if(scripts(), [name](const server_script &held) {
        return held.name == name;
    });
}

void server_state::collect_script_publishes() {
    collect_script_snapshots();

    std::deque<script_publish_batch> done;

    {
        const std::scoped_lock lock(script_publish_mutex());
        done.swap(script_publish_done());
    }

    for (script_publish_batch &batch : done) {
        server_script *script = held_script(batch.name);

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
                        *owner(), file.kind, file.rel, file.path, file.size,
                        std::as_bytes(std::span(file.digest)), true);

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

            std::erase_if(scripts(), [&batch](const server_script &held) {
                return held.name == batch.name;
            });

            continue;
        }

        script->pending = 0;
        script->published = true;
        script->publish_seq = catalog_state_seq();
    }

    script_refresh_list();
}

bool server_state::script_ready(const server_script &script) const {
    if (!script.published || script.pending != 0) {
        return false;
    }

    if (owner() != nullptr && owner()->context().resources != nullptr &&
        owner()->context().resources->missing_count() != 0) {
        return false;
    }

    return std::ranges::none_of(peers(), [&script](const server_peer &peer) {
        return peer.joined && (peer.missing != 0 ||
                               peer.catalog_state_seq <= script.publish_seq);
    });
}

bool server_state::scripts_ready() const {
    return !scripts().empty() &&
           std::ranges::all_of(scripts(), [this](const server_script &script) {
               return script_ready(script);
           });
}
} // namespace manotete::game::net
