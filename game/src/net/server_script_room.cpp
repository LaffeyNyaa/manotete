#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {
/// Where an admin's snapshot archive lives in the room's catalog: a flat file
/// name directly under this prefix, so nothing can point outside it.
constexpr std::string_view snapshot_offer_prefix = "room-scripts/snapshots/";

/// The catalog root every file prepared from one snapshot is published under;
/// the generation follows so two scripts never share a catalog path.
constexpr std::string_view script_catalog_root = "room-scripts/";

constexpr std::string_view snapshot_archive_suffix = ".zip";

/// How long an admin's snapshot may stay unready before the add is refused, so
/// a dead upload never pins a room script slot for the room's whole life.
constexpr std::uint64_t snapshot_timeout_ms = 60000;

server_script *find_script(server_state &state, std::string_view name) {
    for (server_script &entry : state.scripts) {
        if (entry.name == name) {
            return &entry;
        }
    }

    return nullptr;
}

server_script *find_script_generation(server_state &state,
                                      std::uint32_t generation) {
    for (server_script &entry : state.scripts) {
        if (entry.generation == generation) {
            return &entry;
        }
    }

    return nullptr;
}

bool snapshot_rel_claimed(const server_state &state, std::string_view rel) {
    return std::ranges::any_of(
        state.scripts, [rel](const server_script &entry) {
            return !entry.snapshot_rel.empty() && entry.snapshot_rel == rel;
        });
}

/// The extraction root one generation owns; empty while the room has no root
/// yet.
std::string snapshot_root_for(server_state &state, std::uint32_t generation) {
    if (state.script_room_dir.empty()) {
        return {};
    }

    return engine::platform::file::join({
        .directory = state.script_room_dir,
        .name = std::to_string(generation),
    });
}

/// Creates the room's snapshot root once and returns a generation's directory
/// below it; empty when the session has no user directory to extract under.
std::string snapshot_root(server_state &state, std::uint32_t generation) {
    if (state.script_room_dir.empty()) {
        if (state.owner == nullptr || state.owner->game == nullptr ||
            state.owner->game->data == nullptr) {
            return {};
        }

        const std::string &user_dir = state.owner->game->data->user_dir();

        if (user_dir.empty()) {
            return {};
        }

        state.script_room_dir = engine::platform::file::join({
            .directory = user_dir,
            .name = ".manotete_room_scripts_" +
                    engine::platform::file::random_token(16),
        });
    }

    return snapshot_root_for(state, generation);
}

/// Drops one unpublished snapshot entry and reports why to its uploader; the
/// caller decides whether this action itself changed the room script list.
void drop_snapshot_entry(server_state &state, std::uint32_t generation,
                         script_error reason) {
    server_script *entry = find_script_generation(state, generation);

    if (entry == nullptr) {
        return;
    }

    const std::string name = entry->name;
    const std::uint32_t uploader = entry->uploader;

    std::erase_if(state.scripts, [generation](const server_script &candidate) {
        return candidate.generation == generation;
    });

    if (peer_find(state, uploader) != nullptr) {
        server_detail::send_script_result(state, uploader, script_action::Add,
                                          reason, name);
    }

    engine::core::log_warning(engine::i18n::key::logScriptSyncFailed,
                              name.c_str());

    server_detail::script_refresh_list(state);
}

/// Removes any catalog rows one failed snapshot registration published under
/// its prefix, so a half-registered generation never reaches a client later.
void erase_snapshot_catalog(server_state &state, std::string_view prefix) {
    const std::size_t before = state.catalog.size();

    std::erase_if(state.catalog, [prefix](const server_catalog_entry &entry) {
        return entry.owner == 0 && entry.rel.starts_with(prefix);
    });

    if (state.catalog.size() != before) {
        rebuild_rows(state);
    }
}

message_script_list script_list_of(const server_state &state) {
    message_script_list list{};
    const std::size_t count = std::min(state.scripts.size(), max_room_scripts);

    list.count = static_cast<std::uint32_t>(count);

    for (std::size_t index = 0; index < count; ++index) {
        const server_script &entry = state.scripts.at(index);
        message_script_entry &row = list.scripts.at(index);

        wire_copy(row.name, entry.name);
        row.scenes = entry.scenes;
        row.lines = entry.lines;
        row.uploading = entry.published ? 0 : 1;
        row.published = entry.published ? 1 : 0;
        row.synced = server_detail::script_ready(state, entry) ? 1 : 0;
    }

    return list;
}

/// Registers every file prepared from one snapshot under the generation's
/// catalog prefix; a false answer leaves the caller to roll the prefix back.
bool register_snapshot_files(server_state &state, server_script &entry,
                             const script_snapshot_result &result) {
    entry.rel_prefix = std::string{script_catalog_root} +
                       std::to_string(entry.generation) + "/";

    try {
        for (const script_publish_file &file : result.files) {
            const std::string rel = entry.rel_prefix + file.rel;

            if (!register_local_offer(
                    *state.owner, state, file.kind, rel, file.path, file.size,
                    std::as_bytes(std::span(file.digest)), false)) {
                return false;
            }
        }
    } catch (...) {
        return false;
    }

    return true;
}

/// Settles one snapshot worker's answer: registers and publishes its files, or
/// reports the failure and drops whatever the attempt left in the room.
void finish_snapshot_job(server_state &state, script_snapshot_result &result) {
    server_script *entry = find_script_generation(state, result.generation);

    if (entry == nullptr || !entry->uploaded || entry->published) {
        engine::platform::file::remove_tree_quiet(
            snapshot_root_for(state, result.generation));

        return;
    }

    entry->preparing = false;

    if (result.reason != script_error::None || result.store == nullptr ||
        result.files.empty() || result.script_id.empty()) {
        const script_error reason = result.reason == script_error::None
                                        ? script_error::SnapshotInvalid
                                        : result.reason;

        drop_snapshot_entry(state, result.generation, reason);

        engine::platform::file::remove_tree_quiet(
            snapshot_root_for(state, result.generation));

        return;
    }

    if (!register_snapshot_files(state, *entry, result)) {
        erase_snapshot_catalog(state, entry->rel_prefix);

        drop_snapshot_entry(state, result.generation,
                            script_error::StorageFailed);

        engine::platform::file::remove_tree_quiet(
            snapshot_root_for(state, result.generation));

        return;
    }

    entry->store = std::move(result.store);
    entry->script_id = result.script_id;
    entry->scenes = result.scenes;
    entry->lines = result.lines;
    entry->published = true;
    entry->pending = 0;
    entry->publish_seq = state.catalog_state_seq;

    if (entry->store != nullptr) {
        state.script_stores.push_back(entry->store);
    }
}

bool snapshot_transfer_in_flight(server_state &state,
                                 const server_script &entry,
                                 const server_catalog_entry *offer) {
    const server_peer *uploader = peer_find(state, entry.uploader);

    return offer != nullptr && uploader != nullptr && uploader->uploading &&
           hash_equals(std::as_bytes(std::span(uploader->uploading_hash)),
                       std::as_bytes(std::span(offer->hash)));
}

/// Keeps an uploaded snapshot waiting while its transfer is still moving and
/// drops it once the archive has been missing for the timeout.
bool wait_snapshot_resource(server_state &state, server_script &entry,
                            const server_catalog_entry *offer,
                            std::uint32_t generation) {
    const std::uint64_t now = SDL_GetTicks();

    if (snapshot_transfer_in_flight(state, entry, offer)) {
        entry.snapshot_ticks = now;
    }

    if (now - entry.snapshot_ticks > snapshot_timeout_ms) {
        drop_snapshot_entry(state, generation, script_error::SnapshotMissing);
        return false;
    }

    return true;
}

void run_snapshot_submission(
    server_state *room, const script_snapshot_job &job,
    const std::shared_ptr<script_snapshot_result> &result) {
    try {
        *result = server_detail::run_snapshot_job(job);
    } catch (...) {
        *result = script_snapshot_result{};
        result->name = job.name;
        result->generation = job.generation;
        result->uploader = job.uploader;
        result->reason = script_error::StorageFailed;
    }

    try {
        const std::scoped_lock lock(room->script_snapshot_mutex);
        room->script_snapshot_done.push_back(std::move(*result));
    } catch (...) {
        [[maybe_unused]] const std::exception_ptr ignored =
            std::current_exception();
    }
}

bool submit_snapshot_job(server_state &state, server_script &entry,
                         const server_resource &resource,
                         const std::string &root, std::uint64_t now) {
    script_snapshot_job job;
    job.name = entry.name;
    job.generation = entry.generation;
    job.uploader = entry.uploader;
    job.archive_path = resource.path;
    job.root = root;

    auto result = std::make_shared<script_snapshot_result>();
    server_state *room = &state;

    entry.preparing = true;
    entry.snapshot_ticks = now;

    const bool submitted = state.owner->hashes->submit({
        .work = [room, job,
                 result] { run_snapshot_submission(room, job, result); },
        .discard = {},
    });

    if (!submitted) {
        entry.preparing = false;
    }

    return submitted;
}

/// Advances one uploaded snapshot through the catalog and worker pipeline; a
/// false answer means the entry was dropped and the caller must not increment.
bool advance_snapshot_entry(server_state &state, std::uint32_t generation) {
    const std::uint64_t now = SDL_GetTicks();

    server_script *entry = find_script_generation(state, generation);

    if (entry == nullptr || !entry->uploaded || entry->published ||
        entry->preparing) {
        return true;
    }

    const server_catalog_entry *offer =
        catalog_find(state, 0, entry->snapshot_rel);

    if (offer != nullptr && offer->kind != static_cast<std::uint8_t>(
                                               resource_kind::ScriptSnapshot)) {
        drop_snapshot_entry(state, generation, script_error::SnapshotInvalid);
        return false;
    }

    const server_resource *resource =
        offer == nullptr
            ? nullptr
            : state.resource_find(std::as_bytes(std::span(offer->hash)));

    if (resource == nullptr || !resource->available || resource->path.empty()) {
        return wait_snapshot_resource(state, *entry, offer, generation);
    }

    const std::string root = snapshot_root(state, generation);

    if (root.empty() || state.owner == nullptr ||
        state.owner->hashes == nullptr) {
        drop_snapshot_entry(state, generation, script_error::StorageFailed);
        return false;
    }

    if (!submit_snapshot_job(state, *entry, *resource, root, now)) {
        drop_snapshot_entry(state, generation, script_error::StorageFailed);
        return false;
    }

    return true;
}
} // namespace

server_state::~server_state() {
    script_list_sent = {};
    script_list_valid = false;
    scripts.clear();
    script_stores.clear();

    if (!script_room_dir.empty()) {
        engine::platform::file::remove_tree_quiet(script_room_dir);
        script_room_dir.clear();
    }
}

namespace server_detail {
bool script_snapshot_rel_valid(std::string_view rel) {
    if (rel.empty() || rel.find('\\') != std::string_view::npos ||
        rel.find(':') != std::string_view::npos) {
        return false;
    }

    const std::string text{rel};

    if (!engine::platform::archive::safe_relative(text) ||
        !rel.starts_with(snapshot_offer_prefix)) {
        return false;
    }

    const std::string_view name = rel.substr(snapshot_offer_prefix.size());

    return name.size() > snapshot_archive_suffix.size() &&
           name.find('/') == std::string_view::npos &&
           name.ends_with(snapshot_archive_suffix);
}

void send_script_result(server_state &state, std::uint32_t peer,
                        script_action action, script_error reason,
                        std::string_view name) {
    message_script_result result{};

    result.ok = reason == script_error::None ? 1 : 0;
    result.action = static_cast<std::uint8_t>(action);
    result.reason = static_cast<std::uint8_t>(reason);
    wire_copy(result.name, name);

    state.send(peer, msg::ScriptResult, &result, sizeof(result));
}

void script_send_list(server_state &state, std::uint32_t peer) {
    const message_script_list list = script_list_of(state);
    state.send(peer, msg::ScriptList, &list, sizeof(list));
}

void script_refresh_list(server_state &state) {
    const message_script_list list = script_list_of(state);

    if (state.script_list_valid &&
        std::memcmp(&state.script_list_sent, &list, sizeof(list)) == 0) {
        return;
    }

    state.script_list_sent = list;
    state.script_list_valid = true;

    state.broadcast(msg::ScriptList, &list, sizeof(list), false);
}

void handle_script_add(server_state &state, server_peer &peer,
                       const message_script_add &add) {
    const std::string requested = data::name_trim(wire_text(add.name));
    const std::string snapshot_rel{wire_text(add.snapshot)};

    const auto reject = [&state, &peer, &add, &requested](script_error reason) {
        const std::string_view name = requested.empty()
                                          ? wire_text(add.name)
                                          : std::string_view{requested};

        send_script_result(state, peer.id, script_action::Add, reason, name);
    };

    if (!holds_slot(peer) || !peer.admin) {
        reject(script_error::NotAdmin);
        return;
    }

    if (requested.empty() ||
        std::ranges::any_of(requested, [](unsigned char character) {
            return character < 0x20 || character == 0x7F;
        })) {
        reject(script_error::InvalidName);
        return;
    }

    const std::string folded = data::name_folded(requested);

    if (std::ranges::any_of(state.scripts,
                            [&folded](const server_script &entry) {
                                return data::name_folded(entry.name) == folded;
                            })) {
        reject(script_error::DuplicateName);
        return;
    }

    if (state.scripts.size() >= max_room_scripts) {
        reject(script_error::Capacity);
        return;
    }

    if (!script_snapshot_rel_valid(snapshot_rel) ||
        snapshot_rel_claimed(state, snapshot_rel)) {
        reject(script_error::InvalidSnapshot);
        return;
    }

    server_script entry;
    entry.name = requested;
    entry.snapshot_rel = snapshot_rel;
    entry.uploader = peer.id;
    entry.generation = ++state.script_generation;
    entry.uploaded = true;
    entry.snapshot_ticks = SDL_GetTicks();

    state.scripts.push_back(std::move(entry));

    send_script_result(state, peer.id, script_action::Add, script_error::None,
                       requested);

    script_refresh_list(state);
}

void handle_script_remove(server_state &state, server_peer &peer,
                          const message_script_remove &remove) {
    const std::string requested = data::name_trim(wire_text(remove.name));

    if (!holds_slot(peer) || !peer.admin) {
        send_script_result(state, peer.id, script_action::Remove,
                           script_error::NotAdmin, requested);

        return;
    }

    if (requested.empty() || find_script(state, requested) == nullptr) {
        send_script_result(state, peer.id, script_action::Remove,
                           script_error::NotFound, requested);

        return;
    }

    script_remove(state, requested);

    send_script_result(state, peer.id, script_action::Remove,
                       script_error::None, requested);

    script_refresh_list(state);
}

void handle_script_play(server_state &state, server_peer &peer,
                        const message_script_play &play) {
    const std::string requested = data::name_trim(wire_text(play.name));

    if (!holds_slot(peer) || !peer.admin) {
        send_script_result(state, peer.id, script_action::Play,
                           script_error::NotAdmin, requested);

        return;
    }

    std::optional<std::int32_t> teleport;

    if (play.has_teleport != 0) {
        teleport = play.teleport_scene;
    }

    const script_error reason = script_start(state, requested, teleport);

    send_script_result(state, peer.id, script_action::Play, reason, requested);
}

void handle_script_stop(server_state &state, server_peer &peer,
                        const message_script_stop &stop) {
    (void)stop;

    if (!holds_slot(peer) || !peer.admin) {
        send_script_result(state, peer.id, script_action::Stop,
                           script_error::NotAdmin, {});

        return;
    }

    if (!state.script_playback.active) {
        send_script_result(state, peer.id, script_action::Stop,
                           script_error::NotFound, {});

        return;
    }

    const std::string name = state.script_playback.name;

    script_stop(state, false);

    send_script_result(state, peer.id, script_action::Stop, script_error::None,
                       name);
}

void collect_script_snapshots(server_state &state) {
    std::deque<script_snapshot_result> done;

    {
        const std::scoped_lock lock(state.script_snapshot_mutex);
        done.swap(state.script_snapshot_done);
    }

    for (script_snapshot_result &result : done) {
        finish_snapshot_job(state, result);
    }

    for (std::size_t index = 0; index < state.scripts.size();) {
        if (advance_snapshot_entry(state, state.scripts.at(index).generation)) {
            ++index;
        }
    }
}

void script_uploader_left(server_state &state, std::uint32_t uploader) {
    if (uploader == 0) {
        return;
    }

    const std::size_t scripts_before = state.scripts.size();

    std::erase_if(state.scripts, [uploader](const server_script &entry) {
        return entry.uploaded && entry.uploader == uploader && !entry.published;
    });

    bool changed = state.scripts.size() != scripts_before;

    std::unordered_set<std::string> referenced;

    for (const server_script &entry : state.scripts) {
        if (!entry.snapshot_rel.empty()) {
            referenced.insert(entry.snapshot_rel);
        }
    }

    const std::size_t catalog_before = state.catalog.size();

    std::erase_if(state.catalog, [uploader, &referenced](
                                     const server_catalog_entry &entry) {
        return entry.kind ==
                   static_cast<std::uint8_t>(resource_kind::ScriptSnapshot) &&
               entry.provider == uploader && !referenced.contains(entry.rel);
    });

    if (state.catalog.size() != catalog_before) {
        rebuild_rows(state);
        changed = true;
    }

    if (changed) {
        script_refresh_list(state);
    }
}
} // namespace server_detail
} // namespace manotete::game::net
