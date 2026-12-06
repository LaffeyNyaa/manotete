#include "mano/game/net/session.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/core/sha256.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/assets/voice.h"
#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/net/server.h"
#include "mano/game/net/voice_prep.h"

namespace mano::game::net {
namespace {

constexpr float boot_progress_bind = 0.02f;
constexpr float boot_progress_hash_from = 0.03f;
constexpr float boot_progress_hash_span = 0.07f;
constexpr float boot_progress_connect = 0.12f;
constexpr float boot_progress_wait = 0.15f;

/** The band the speech model loading crawls through; the loader reports no
    numeric progress, so the bar advances on an estimate while the detail text
    names the model that is loading. */
constexpr float boot_progress_tts_from = 0.15f;

constexpr float boot_progress_tts_span = 0.15f;
constexpr float boot_progress_mt_from = 0.30f;
constexpr float boot_progress_mt_span = 0.08f;

/** The band the host clones its own role voices through. It must stay at or
    below `boot_progress_done`, because the bar never moves backwards once the
    sync phase takes over. */
constexpr float boot_progress_clone_from = 0.38f;

constexpr float boot_progress_clone_span = 0.02f;

constexpr float boot_progress_crawl_cap = 0.95f;

constexpr std::uint64_t boot_tts_estimate_ms = 90000;
constexpr std::uint64_t boot_mt_estimate_ms = 60000;

constexpr float boot_progress_done = 0.40f;

/** The local file backing a prepared character's first sprite. */
std::string preview_file(const core::state &game,
                         const data::character &character_data) {
    if (character_data.expressions.empty()) {
        return {};
    }

    return game.data->path(character_data.expressions.front().sprite);
}

const data::character *find_character(const core::state &game,
                                      const std::string &id) {
    for (const data::character &candidate : game.data->characters()) {
        if (candidate.id == id) {
            return &candidate;
        }
    }

    return nullptr;
}

/** Collects, on the main thread, the files whose digests the server needs. */
std::vector<std::string> snapshot_boot_paths(const session &session_data) {
    std::vector<std::string> paths;
    core::state &game = *session_data.game;

    if (session_data.map_index < game.data->maps().size()) {
        const data::map &map_data = game.data->maps()[session_data.map_index];

        if (!map_data.thumbnail.empty()) {
            paths.push_back(game.data->path(map_data.thumbnail));
        }
    }

    if (!session_data.host_roles && !game.lobby.host_roles) {
        return paths;
    }

    for (const core::host_role &prepared : game.lobby.prepared_roles) {
        const data::character *source =
            find_character(game, prepared.character_id);

        if (source == nullptr) {
            continue;
        }

        const std::string path = preview_file(game, *source);

        if (!path.empty()) {
            paths.push_back(path);
        }
    }

    return paths;
}

void submit_boot_hash(session &session_data, const std::string &path) {
    auto slot = std::make_shared<boot_hash_slot>();
    slot->path = path;
    session *owner = &session_data;

    const bool submitted = session_data.hashes->submit([owner, slot]() {
        try {
            slot->ok = engine::platform::file::exists(slot->path);

            if (slot->ok) {
                slot->digest = engine::core::sha256_file(slot->path);
            }
        } catch (const std::exception &) {
            slot->ok = false;
        }

        const std::lock_guard<std::mutex> lock(owner->boot_mutex);
        owner->boot_done.push_back(slot);
    });

    if (submitted) {
        ++session_data.boot_hash_total;
        session_data.boot_hash_paths.push_back(path);
    }
}

void queue_boot_hashes(session &session_data) {
    for (const std::string &path : snapshot_boot_paths(session_data)) {
        const bool seen = std::find(session_data.boot_hash_paths.begin(),
                                    session_data.boot_hash_paths.end(),
                                    path) != session_data.boot_hash_paths.end();

        if (!seen) {
            submit_boot_hash(session_data, path);
        }
    }
}

void start_voice(session &session_data) {
    if (!session_data.voice_synthesis) {
        return;
    }

    session_data.voice_started = SDL_GetTicks();

    try {
        session_data.voice = std::make_unique<assets::voice>(
            session_data.game->data->user_dir());

        session_data.voice->start(session_data.voice_translation,
                                  session_data.voice_backend);
    } catch (const std::exception &) {
        session_data.voice.reset();
        session_data.voice_synthesis = false;
        session_data.voice_translation = false;
    }
}

/** Catalogues one file this machine serves straight from its data directory.
    A room without a client has nothing else to offer its players, so the host
    serves them itself; a file that cannot be hashed is simply not served. The
    file is registered as owned so this machine keeps reading that original
    instead of a cached copy of it. */
bool publish_local_file(session &session_data, resource_kind kind,
                        const std::string &rel) {
    const std::string path = session_data.game->data->path(rel);
    const std::optional<std::size_t> size = engine::platform::file::size(path);

    if (!size || *size == 0 ||
        static_cast<std::uint64_t>(*size) > max_offer_bytes) {
        return false;
    }

    engine::core::sha256_digest digest;

    try {
        digest = engine::core::sha256_file(path);
    } catch (const std::exception &) {
        return false;
    }

    message_upload_offer offer{};
    std::copy(digest.begin(), digest.end(), offer.hash);
    offer.size = static_cast<std::uint32_t>(*size);
    offer.owner = 0;
    offer.kind = static_cast<std::uint8_t>(kind);
    wire_copy(offer.rel, sizeof(offer.rel), rel);

    server_state &state = *session_data.server_state;
    server_catalog_entry *entry = state.catalog_add(offer);

    if (entry == nullptr) {
        return false;
    }

    entry->provider = 0;

    server_resource *resource =
        state.resource_ensure(entry->hash.data(), entry->size, entry->rel);

    if (resource == nullptr) {
        return false;
    }

    resource->available = true;
    resource->path = path;

    owned_add(session_data, digest.data(), rel.c_str(), path.c_str(),
              static_cast<std::uint8_t>(kind), 0);

    message_catalog_entry message{};
    std::memcpy(message.hash, entry->hash.data(), hash_size);
    message.size = entry->size;
    message.owner = entry->owner;
    message.kind = entry->kind;
    message.available = resource->available ? 1 : 0;
    wire_copy(message.rel, sizeof(message.rel), entry->rel);
    state.broadcast(msg::CatalogEntry, &message, sizeof(message), false);

    return true;
}

/** Publishes the map the room plays and, when the room supplies the role list,
    the characters it can be played with. */
void publish_local_room(session &session_data) {
    const data::map *map_data = server_map(*session_data.server_state);

    if (map_data == nullptr) {
        return;
    }

    if (!publish_local_file(session_data, resource_kind::MapJson,
                            std::format("maps/{}/map.json", map_data->id))) {
        set_error(session_data, engine::i18n::key::cliMapUnreadable);
        return;
    }

    if (!map_data->thumbnail.empty()) {
        publish_local_file(session_data, resource_kind::MapThumbnail,
                           map_data->thumbnail);
    }

    for (const data::scene &scene_data : map_data->scenes) {
        if (!scene_data.image.empty()) {
            publish_local_file(session_data, resource_kind::MapScene,
                               scene_data.image);
        }
    }

    for (const data::music_track &music : map_data->musics) {
        if (!music.rel.empty()) {
            publish_local_file(session_data, resource_kind::MapMusic,
                               music.rel);
        }
    }

    if (!session_data.game->lobby.host_roles) {
        return;
    }

    for (const core::host_role &prepared :
         session_data.game->lobby.prepared_roles) {
        for (const data::character &character_data :
             session_data.game->data->characters()) {
            if (character_data.id != prepared.character_id) {
                continue;
            }

            const bool served = publish_local_file(
                session_data, resource_kind::CharacterJson,
                std::format("characters/{}/character.json", character_data.id));

            if (served) {
                for (const data::expression &expression_data :
                     character_data.expressions) {
                    publish_local_file(session_data,
                                       resource_kind::CharacterSprite,
                                       expression_data.sprite);
                }

                if (!character_data.voice.empty()) {
                    publish_local_file(session_data,
                                       resource_kind::CharacterVoice,
                                       character_data.voice);
                }

                for (const data::preset &preset_data : character_data.presets) {
                    if (!preset_data.voice.empty()) {
                        publish_local_file(session_data,
                                           resource_kind::CharacterPresetVoice,
                                           preset_data.voice);
                    }
                }
            }

            break;
        }
    }
}

void bind_server(session &session_data) {
    if (!session_data.host) {
        if (!session_data.client->connect(session_data.join_host,
                                          session_data.join_port)) {
            set_error(session_data, engine::i18n::key::netConnectServerFailed);
            return;
        }

        session_data.boot = boot_step::WaitReady;
        return;
    }

    /** The capacity applies to players who entered the room, so the connections
        of everyone still on the join screen are kept on top of it. */
    const std::size_t max_clients =
        static_cast<std::size_t>(session_data.capacity) + lobby_viewer_slots;

    if (!session_data.server->listen(session_data.listen_port, max_clients)) {
        set_error(session_data, engine::i18n::key::errPortInvalid);
        return;
    }

    session_data.server_started = true;

    engine::core::log_info(
        engine::i18n::key::logServerStarted,
        static_cast<unsigned long long>(session_data.listen_port));

    start_voice(session_data);
    queue_boot_hashes(session_data);
    session_data.boot = boot_step::PrepareRoles;
}

void prepare_roles(session &session_data) {
    while (session_data.hashes->poll()) {
    }

    std::shared_ptr<boot_hash_slot> slot;

    for (;;) {
        {
            const std::lock_guard<std::mutex> lock(session_data.boot_mutex);

            if (session_data.boot_done.empty()) {
                break;
            }

            slot = std::move(session_data.boot_done.front());
            session_data.boot_done.pop_front();
        }

        if (slot->ok) {
            session_data.digests.by_path[slot->path] = slot->digest;
        }

        ++session_data.boot_hash_done;
    }

    if (session_data.boot_hash_done < session_data.boot_hash_total) {
        return;
    }

    session_data.server_state = create(session_data, session_data.digests);

    if (!session_data.server_state) {
        set_error(session_data, engine::i18n::key::netConnectServerFailed);
        return;
    }

    if (session_data.serve_only) {
        publish_local_room(session_data);

        if (session_data.current_stage == stage::Closed) {
            return;
        }
    }

    session_data.boot = boot_step::Connect;
}

void connect_local(session &session_data) {
    if (session_data.serve_only) {
        session_data.boot = boot_step::Done;
        session_data.current_stage = stage::Serving;
        return;
    }

    if (!session_data.client->connect("127.0.0.1", session_data.listen_port)) {
        set_error(session_data, engine::i18n::key::netConnectServerFailed);
        return;
    }

    session_data.client_connected = true;
    session_data.boot = boot_step::WaitReady;
}

void wait_ready(session &session_data) {
    if (!session_data.welcome_received) {
        return;
    }

    if (session_data.voice &&
        session_data.voice->state() == assets::voice_state::Loading) {
        return;
    }

    if (session_data.host && session_data.host_roles &&
        session_data.voice_synthesis && session_data.voice) {
        session_data.boot = boot_step::VoiceClone;
        return;
    }

    session_data.boot = boot_step::Done;
    session_data.current_stage = stage::Preview;
}

void clone_host_voices(session &session_data) {
    voice_prep_queue_roles(session_data);

    const voice_prep_state progress = voice_prep_progress(session_data);

    if (progress.done < progress.total) {
        return;
    }

    session_data.boot = boot_step::Done;
    session_data.current_stage = stage::Preview;
}

} // namespace

void advance_boot(session &session_data) {
    if (session_data.current_stage != stage::Connecting) {
        return;
    }

    switch (session_data.boot) {
    case boot_step::BindServer:
        bind_server(session_data);
        break;

    case boot_step::PrepareRoles:
        prepare_roles(session_data);
        break;

    case boot_step::Connect:
        connect_local(session_data);
        break;

    case boot_step::WaitReady:
        wait_ready(session_data);
        break;

    case boot_step::VoiceClone:
        clone_host_voices(session_data);
        break;

    case boot_step::Done:
        break;
    }
}

float boot_progress(const session &session_data) {
    switch (session_data.boot) {
    case boot_step::BindServer:
        return boot_progress_bind;

    case boot_step::PrepareRoles: {
        if (session_data.boot_hash_total == 0) {
            return boot_progress_hash_from + boot_progress_hash_span;
        }

        const float fraction = static_cast<float>(session_data.boot_hash_done) /
                               static_cast<float>(session_data.boot_hash_total);

        return boot_progress_hash_from +
               boot_progress_hash_span * SDL_min(1.0f, fraction);
    }

    case boot_step::Connect:
        return boot_progress_connect;

    case boot_step::WaitReady: {
        if (session_data.voice != nullptr && session_data.voice_started != 0 &&
            session_data.voice->state() == assets::voice_state::Loading) {
            const double elapsed = static_cast<double>(
                SDL_GetTicks() - session_data.voice_started);

            const bool translating =
                session_data.voice->phase() == assets::voice_phase::Translation;

            const double estimate = static_cast<double>(
                translating ? boot_mt_estimate_ms : boot_tts_estimate_ms);

            const double crawl =
                SDL_min(static_cast<double>(boot_progress_crawl_cap),
                        elapsed / estimate);

            return translating
                       ? boot_progress_mt_from +
                             boot_progress_mt_span * static_cast<float>(crawl)
                       : boot_progress_tts_from +
                             boot_progress_tts_span * static_cast<float>(crawl);
        }

        return boot_progress_wait;
    }

    case boot_step::VoiceClone: {
        const voice_prep_state progress = voice_prep_progress(session_data);

        if (progress.total == 0) {
            return boot_progress_clone_from + boot_progress_clone_span;
        }

        const float fraction = static_cast<float>(progress.done) /
                               static_cast<float>(progress.total);

        return boot_progress_clone_from +
               boot_progress_clone_span * SDL_min(1.0f, fraction);
    }

    case boot_step::Done:
        return boot_progress_done;
    }

    return boot_progress_bind;
}

std::string_view boot_detail_key(const session &session_data) {
    if (session_data.host && session_data.voice &&
        session_data.voice->state() == assets::voice_state::Loading) {
        return session_data.voice->phase() == assets::voice_phase::Translation
                   ? engine::i18n::key::netLoadingTranslateModel
                   : engine::i18n::key::netLoadingTtsModel;
    }

    switch (session_data.boot) {
    case boot_step::BindServer:
        return engine::i18n::key::netBindingPort;

    case boot_step::PrepareRoles:
        return engine::i18n::key::netPreparingRoom;

    case boot_step::Connect:
    case boot_step::WaitReady:
    case boot_step::VoiceClone:
    case boot_step::Done:
        break;
    }

    return engine::i18n::key::netWaitingServer;
}

} // namespace mano::game::net
