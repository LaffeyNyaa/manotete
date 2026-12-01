#include "mano/game/net/session.h"

#include <cmath>
#include <cstring>
#include <format>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/assets/cache.h"
#include "mano/game/assets/voice.h"
#include "mano/game/net/resource_store.h"
#include "mano/game/net/voice_prep.h"
#include "mano/game/play/music.h"

namespace mano::game::net {
namespace {

using json = nlohmann::ordered_json;

constexpr std::uint64_t sync_speed_window_ms = 500;

bool map_load(session &session_data);

void preload_map(session &session_data) {
    if (session_data.game->assets == nullptr) {
        return;
    }

    if (!session_data.map.thumbnail.empty()) {
        session_data.game->assets->prefetch(session_data.map.thumbnail);
    }

    for (const session_scene &scene_data : session_data.map.scenes) {
        if (!scene_data.image.empty()) {
            session_data.game->assets->prefetch(scene_data.image);
        }
    }
}

bool character_load(session &session_data, session_player &player);

void preload_character(session &session_data, session_player &player) {
    if (session_data.game->assets == nullptr) {
        return;
    }

    for (const session_expression &expression_data :
         player.character.expressions) {
        if (!expression_data.path.empty()) {
            session_data.game->assets->texture(expression_data.path);
        }
    }
}

} // namespace

owned_resource *owned_add(session &session_data,
                          const std::uint8_t hash[hash_size], const char *rel,
                          const char *path, std::uint8_t kind,
                          std::uint32_t owner) {
    for (owned_resource &owned : session_data.owned) {
        if (owned.rel != rel) {
            continue;
        }

        /** A file offered again after its contents changed has to be served
            under its new digest, or the upload request that arrives for the
            new hash finds nothing here and the room waits forever. */
        if (!hash_equals(owned.hash.data(), hash)) {
            std::memcpy(owned.hash.data(), hash, hash_size);
            owned.path = path;
        }

        owned.kind = kind;
        owned.owner = owner;

        return &owned;
    }

    owned_resource owned;
    std::memcpy(owned.hash.data(), hash, hash_size);
    owned.rel = rel;
    owned.path = path;
    owned.kind = kind;
    owned.owner = owner;
    session_data.owned.push_back(std::move(owned));
    return &session_data.owned.back();
}

const owned_resource *owned_find_hash(const session &session_data,
                                      const std::uint8_t hash[hash_size]) {
    for (const owned_resource &owned : session_data.owned) {
        if (hash_equals(owned.hash.data(), hash)) {
            return &owned;
        }
    }

    return nullptr;
}

const owned_resource *owned_find_rel(const session &session_data,
                                     const std::string &rel) {
    for (const owned_resource &owned : session_data.owned) {
        if (owned.rel == rel) {
            return &owned;
        }
    }

    return nullptr;
}

void release_character(session &session_data, session_player &player) {
    if (!player.character.loaded) {
        return;
    }

    if (session_data.game->assets != nullptr) {
        for (const session_expression &expression_data :
             player.character.expressions) {
            if (!expression_data.path.empty()) {
                session_data.game->assets->drop(expression_data.path);
            }
        }
    }

    player.character = session_character{};
}

void map_clear(session_map &map_data) { map_data = session_map{}; }

namespace {

bool map_load(session &session_data) {
    if (session_data.map_loaded) {
        return true;
    }

    const std::string rel =
        std::format("maps/{}/map.json", session_data.map_id);

    const resource_entry *entry = session_data.resources->find_rel(0, rel);

    if (entry == nullptr || !entry->available) {
        return false;
    }

    std::string text;

    try {
        text = engine::platform::file::read_text(entry->path);
    } catch (const std::exception &) {
        return false;
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded()) {
        return false;
    }

    map_clear(session_data.map);
    session_data.map.id = session_data.map_id;
    session_data.map.name = session_data.map_name;
    session_data.map.spawn_scene = -1;

    if (const auto it = root.find("name");
        it != root.end() && it->is_string()) {
        session_data.map.name = it->get<std::string>();
    }

    if (const auto it = root.find("spawn_scene");
        it != root.end() && it->is_number()) {
        session_data.map.spawn_scene = it->get<int>();
    }

    if (const auto it = root.find("thumbnail");
        it != root.end() && it->is_string()) {
        session_data.map.thumbnail =
            resource_path(session_data, 0, it->get<std::string>());
    }

    if (session_data.map.thumbnail.empty()) {
        session_data.map.thumbnail = session_data.thumbnail_path;
    }

    const auto scenes = root.find("scenes");
    const bool scenes_valid = scenes != root.end() && scenes->is_array();

    if (scenes_valid) {
        session_data.map.scenes.reserve(scenes->size());

        for (const json &item : *scenes) {
            if (!item.is_object()) {
                continue;
            }

            session_scene target;

            if (const auto scene_name = item.find("name");
                scene_name != item.end() && scene_name->is_string()) {
                target.name = scene_name->get<std::string>();
            }

            if (const auto image = item.find("image");
                image != item.end() && image->is_string()) {
                target.image =
                    resource_path(session_data, 0, image->get<std::string>());
            }

            if (const auto position = item.find("position");
                position != item.end() && position->is_array() &&
                position->size() == 3) {
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const json &value = (*position)[axis];

                    if (value.is_number()) {
                        target.position[axis] =
                            static_cast<float>(value.get<double>());
                    }
                }
            }

            if (const auto yaw = item.find("yaw");
                yaw != item.end() && yaw->is_number()) {
                target.yaw = static_cast<float>(yaw->get<double>());
            }

            if (const auto indoor_echo = item.find("indoor_echo");
                indoor_echo != item.end() && indoor_echo->is_boolean()) {
                target.indoor_echo = indoor_echo->get<bool>();
            }

            if (const auto adjacent = item.find("adjacent");
                adjacent != item.end() && adjacent->is_array()) {
                for (const json &value : *adjacent) {
                    if (value.is_number()) {
                        target.adjacent.push_back(value.get<int>());
                    }
                }
            }

            if (const auto music_id = item.find("music_id");
                music_id != item.end() && music_id->is_string()) {
                target.music_id = music_id->get<std::string>();
            }

            session_data.map.scenes.push_back(std::move(target));
        }
    }

    if (const auto musics = root.find("musics");
        musics != root.end() && musics->is_array()) {
        session_data.map.musics.reserve(musics->size());

        for (const json &item : *musics) {
            if (!item.is_object()) {
                continue;
            }

            const auto id = item.find("id");
            const auto rel_field = item.find("rel");

            if (id == item.end() || !id->is_string() ||
                id->get<std::string>().empty() || rel_field == item.end() ||
                !rel_field->is_string() ||
                rel_field->get<std::string>().empty()) {
                continue;
            }

            session_music music;
            music.id = id->get<std::string>();

            music.path =
                resource_path(session_data, 0, rel_field->get<std::string>());

            if (const auto name = item.find("name");
                name != item.end() && name->is_string()) {
                music.name = name->get<std::string>();
            }

            if (const auto gain = item.find("gain");
                gain != item.end() && gain->is_number()) {
                music.gain = static_cast<float>(
                    SDL_clamp(gain->get<double>(), 0.0, 16.0));
            }

            if (const auto global = item.find("global");
                global != item.end() && global->is_boolean()) {
                music.global = global->get<bool>();
            }

            session_data.map.musics.push_back(std::move(music));
        }
    }

    session_data.map_loaded = !session_data.map.scenes.empty();

    return session_data.map_loaded;
}

bool character_load(session &session_data, session_player &player) {
    if (player.info.character_id[0] == '\0') {
        return false;
    }

    if (player.character.loaded &&
        player.character.id == player.info.character_id) {
        return true;
    }

    const std::string rel =
        std::format("characters/{}/character.json",
                    wire_text(player.info.character_id, id_capacity));

    const resource_entry *entry =
        session_data.resources->find_rel(player.info.resource_owner, rel);

    if (entry == nullptr || !entry->available) {
        return false;
    }

    std::string text;

    try {
        text = engine::platform::file::read_text(entry->path);
    } catch (const std::exception &) {
        return false;
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded()) {
        return false;
    }

    release_character(session_data, player);
    session_character &character_data = player.character;
    character_data.id = player.info.character_id;
    character_data.name = player.info.character_name;
    std::memcpy(character_data.color.data(), player.info.color, 3);
    character_data.gender = data::gender_kind::Other;
    character_data.loaded = true;

    if (const auto it = root.find("name");
        it != root.end() && it->is_string()) {
        character_data.name = it->get<std::string>();
    }

    if (const auto it = root.find("color");
        it != root.end() && it->is_array() && it->size() == 3) {
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const json &value = (*it)[channel];

            if (value.is_number()) {
                character_data.color[channel] = static_cast<std::uint8_t>(
                    SDL_clamp(static_cast<int>(value.get<double>()), 0, 255));
            }
        }
    }

    if (const auto it = root.find("gender");
        it != root.end() && it->is_number()) {
        character_data.gender =
            static_cast<data::gender_kind>(SDL_clamp(it->get<int>(), 0, 2));
    }

    if (const auto it = root.find("tts_language");
        it != root.end() && it->is_number()) {
        character_data.speech_language = static_cast<data::tts_language>(
            SDL_clamp(it->get<int>(), 0,
                      static_cast<int>(data::tts_language::Count) - 1));
    }

    if (const auto it = root.find("voice"); it != root.end() &&
                                            it->is_string() &&
                                            !it->get<std::string>().empty()) {
        character_data.voice_rel = it->get<std::string>();

        character_data.voice = resource_path(
            session_data, player.info.resource_owner, character_data.voice_rel);
    }

    if (const auto it = root.find("expressions");
        it != root.end() && it->is_array()) {
        character_data.expressions.reserve(it->size());

        for (const json &item : *it) {
            if (!item.is_object()) {
                continue;
            }

            const auto expression_name = item.find("name");
            const auto sprite = item.find("sprite");

            if (expression_name == item.end() ||
                !expression_name->is_string() || sprite == item.end() ||
                !sprite->is_string()) {
                continue;
            }

            session_expression target;
            target.name = expression_name->get<std::string>();
            target.rel = sprite->get<std::string>();

            target.path = resource_path(session_data,
                                        player.info.resource_owner, target.rel);

            character_data.expressions.push_back(std::move(target));
        }
    }

    if (const auto it = root.find("terms");
        it != root.end() && it->is_array()) {
        for (const json &item : *it) {
            if (!item.is_object()) {
                continue;
            }

            const auto source = item.find("source");
            const auto target = item.find("target");

            if (source == item.end() || !source->is_string() ||
                target == item.end() || !target->is_string()) {
                continue;
            }

            data::term term_data;
            term_data.source = source->get<std::string>();
            term_data.target = target->get<std::string>();
            character_data.terms.push_back(std::move(term_data));
        }
    }

    return true;
}

void resolve_character(session &session_data, session_player &player) {
    bool ready = false;

    for (session_expression &expression_data : player.character.expressions) {
        if (expression_data.path.empty() && !expression_data.rel.empty()) {
            expression_data.path = resource_path(
                session_data, player.info.resource_owner, expression_data.rel);

            if (!expression_data.path.empty()) {
                ready = true;
            }
        }
    }

    if (player.character.voice.empty() && !player.character.voice_rel.empty()) {
        player.character.voice =
            resource_path(session_data, player.info.resource_owner,
                          player.character.voice_rel);
    }

    if (ready) {
        preload_character(session_data, player);
    }
}

} // namespace

void refresh_runtime(session &session_data) {
    if (!session_data.map_loaded && map_load(session_data)) {
        preload_map(session_data);
    }

    for (session_player &player : session_data.players) {
        if (player.character.loaded &&
            player.character.id == player.info.character_id) {
            resolve_character(session_data, player);
            continue;
        }

        if (character_load(session_data, player)) {
            preload_character(session_data, player);
        }
    }
}

void run_load_task(session &session_data) {
    if (session_data.load_task == 0) {
        map_load(session_data);
        preload_map(session_data);
    } else {
        const std::size_t index =
            static_cast<std::size_t>(session_data.load_task) - 1;

        if (index < session_data.players.size()) {
            session_player &player = session_data.players[index];

            if (character_load(session_data, player)) {
                preload_character(session_data, player);
            } else if (player.info.character_id[0] != '\0') {
                const std::string id{
                    wire_text(player.info.character_id, id_capacity)};

                engine::core::log_error(engine::i18n::key::logCharacterMissing,
                                        id.c_str());
            }
        }
    }

    ++session_data.load_task;
}

namespace {

/** The loading title for one explicit wait reason. */
std::string_view wait_title(accept_wait reason) {
    switch (reason) {
    case accept_wait::Ready:
        return engine::i18n::key::netWaitReady;

    case accept_wait::Resources:
        return engine::i18n::key::netWaitResources;

    case accept_wait::Uploads:
        return engine::i18n::key::netWaitUploads;

    case accept_wait::VoiceRole:
        return engine::i18n::key::netWaitVoiceRole;

    case accept_wait::VoicePrint:
        return engine::i18n::key::netWaitVoicePrint;

    default:
        return engine::i18n::key::netEnteringRoom;
    }
}

/** Fills `detail` with the player or the resource count a wait status blames.
 */
void wait_detail(session &session_data, char *detail, std::size_t capacity) {
    if (session_data.wait_player != session_data.self_id) {
        session_player *player =
            session_data.player_by_id(session_data.wait_player);

        if (player != nullptr) {
            const std::string name{
                wire_text(player->info.nickname, name_capacity)};

            if (!name.empty()) {
                SDL_snprintf(
                    detail, capacity,
                    engine::i18n::tr(engine::i18n::key::netWaitPlayer).data(),
                    name.c_str());

                return;
            }
        }
    }

    if (session_data.wait_reason == accept_wait::Resources &&
        session_data.wait_missing > 0) {
        SDL_snprintf(
            detail, capacity,
            engine::i18n::tr(engine::i18n::key::netWaitMissing).data(),
            static_cast<unsigned long long>(session_data.wait_missing));
    }
}

/** The title and the done/total detail of a voice phase. The host clones the
    voices of the roles it supplies so the room has them before anybody picks
    one, and a joining client prepares the voices it plays; both stages show
    the same counts but name themselves differently. */
void voice_progress_text(const session &session_data,
                         const voice_prep_state &prep, std::string_view &title,
                         char *detail, std::size_t capacity) {
    const bool online = session_data.voice_backend.tts_online;

    title = online ? engine::i18n::key::loadingVoiceClone
                   : engine::i18n::key::loadingVoiceprint;

    SDL_snprintf(
        detail, capacity,
        engine::i18n::tr(online ? engine::i18n::key::loadingVoiceCloneDetail
                                : engine::i18n::key::netVoiceprintStats)
            .data(),
        static_cast<unsigned long long>(prep.done),
        static_cast<unsigned long long>(prep.total));
}

} // namespace

void update_progress(session &session_data) {
    float target = 0.0f;
    std::string_view title = engine::i18n::key::loadingTitle;
    char detail[reason_capacity * 2] = "";

    switch (session_data.loading_step) {
    case loading_phase::StartServer: {
        target = boot_progress(session_data);

        if (session_data.boot == boot_step::VoiceClone) {
            const voice_prep_state prep = voice_prep_progress(session_data);

            voice_progress_text(session_data, prep, title, detail,
                                sizeof(detail));

            break;
        }

        title = engine::i18n::key::loadingStartServer;

        SDL_strlcpy(detail,
                    engine::i18n::tr(boot_detail_key(session_data)).data(),
                    sizeof(detail));

        break;
    }

    case loading_phase::Sync: {
        const std::uint64_t total = session_data.resources->total_bytes();

        const std::uint64_t available =
            session_data.resources->available_bytes();

        const float fraction =
            total > 0 ? static_cast<float>(static_cast<double>(available) /
                                           static_cast<double>(total))
                      : 1.0f;

        target = 0.40f + 0.35f * fraction;
        title = engine::i18n::key::loadingSyncResources;

        std::string_view label = engine::i18n::key::loadingSyncResources;

        if (session_data.download_index >= 0) {
            const resource_entry *entry = session_data.resources->at(
                static_cast<std::size_t>(session_data.download_index));

            if (entry != nullptr) {
                label =
                    entry->kind == static_cast<std::uint8_t>(
                                       resource_kind::CharacterJson) ||
                            entry->kind ==
                                static_cast<std::uint8_t>(
                                    resource_kind::CharacterSprite) ||
                            entry->kind == static_cast<std::uint8_t>(
                                               resource_kind::CharacterVoice)
                        ? engine::i18n::key::netSyncCharacterAssets
                        : engine::i18n::key::netSyncMapAssets;
            }
        }

        SDL_snprintf(
            detail, sizeof(detail),
            engine::i18n::tr(engine::i18n::key::netSyncStats).data(),
            engine::i18n::tr(label).data(),
            static_cast<double>(session_data.sync_speed),
            static_cast<double>(static_cast<float>(available) / 1048576.0f),
            static_cast<double>(static_cast<float>(total) / 1048576.0f));

        if (session_data.catalog_complete &&
            session_data.resources->missing_count() == 0) {
            target = 0.75f;

            SDL_strlcpy(detail,
                        engine::i18n::tr(engine::i18n::key::netSyncDone).data(),
                        sizeof(detail));
        }

        break;
    }

    case loading_phase::Load: {
        const std::uint32_t pending = session_data.game->assets != nullptr
                                          ? session_data.game->assets->pending()
                                          : 0;

        target =
            pending > 0
                ? 0.97f
                : 0.78f +
                      0.20f *
                          (session_data.load_tasks > 0
                               ? static_cast<float>(session_data.load_task) /
                                     static_cast<float>(session_data.load_tasks)
                               : 1.0f);

        title = engine::i18n::key::loadingLoadResources;

        SDL_strlcpy(
            detail,
            pending > 0
                ? engine::i18n::tr(engine::i18n::key::netUploadingTextures)
                      .data()
            : session_data.load_task == 0
                ? engine::i18n::tr(engine::i18n::key::netReadingMaps).data()
                : engine::i18n::tr(engine::i18n::key::netReadingCharacters)
                      .data(),
            sizeof(detail));

        break;
    }

    case loading_phase::Voiceprint: {
        const voice_prep_state prep = voice_prep_progress(session_data);

        const float fraction =
            prep.total > 0
                ? static_cast<float>(prep.done) / static_cast<float>(prep.total)
                : 1.0f;

        target = 0.97f + 0.02f * fraction;

        voice_progress_text(session_data, prep, title, detail, sizeof(detail));

        break;
    }

    case loading_phase::Wait: {
        target = 0.99f;

        if (!session_data.wait_status_received ||
            session_data.wait_reason == accept_wait::None ||
            (session_data.wait_reason == accept_wait::Ready &&
             session_data.wait_player == session_data.self_id)) {
            title = engine::i18n::key::netEnteringRoom;
            break;
        }

        title = wait_title(session_data.wait_reason);
        wait_detail(session_data, detail, sizeof(detail));

        break;
    }
    default:
        break;
    }

    session_data.progress_target = SDL_clamp(target, 0.0f, 1.0f);
    session_data.loading_title = engine::i18n::tr(title);
    session_data.loading_detail = detail;

    session_data.loading_error.clear();

    const bool in_voice_phase =
        session_data.loading_step == loading_phase::Voiceprint ||
        (session_data.loading_step == loading_phase::StartServer &&
         session_data.boot == boot_step::VoiceClone);

    if (in_voice_phase && session_data.voice != nullptr &&
        session_data.voice->failure_count() > 0) {
        const std::size_t failures = session_data.voice->failure_count();
        const std::string reason = session_data.voice->failure();
        char error_text[reason_capacity * 4] = "";

        if (reason.empty()) {
            SDL_snprintf(
                error_text, sizeof(error_text),
                engine::i18n::tr(engine::i18n::key::loadingVoiceFailed).data(),
                static_cast<unsigned long long>(failures));
        } else {
            SDL_snprintf(
                error_text, sizeof(error_text),
                engine::i18n::tr(engine::i18n::key::loadingVoiceFailedReason)
                    .data(),
                static_cast<unsigned long long>(failures), reason.c_str());
        }

        session_data.loading_error = error_text;
    }

    const float step = session_data.delta_time * 6.0f;

    session_data.progress_shown +=
        (session_data.progress_target - session_data.progress_shown) *
        SDL_min(1.0f, step);

    if (std::fabs(session_data.progress_target - session_data.progress_shown) <
        0.002f) {
        session_data.progress_shown = session_data.progress_target;
    }
}

void update_speed(session &session_data, std::uint64_t now) {
    if (session_data.speed_ticks == 0) {
        session_data.speed_ticks = now;
        return;
    }

    const std::uint64_t elapsed = now - session_data.speed_ticks;

    if (elapsed < sync_speed_window_ms) {
        return;
    }

    session_data.sync_speed =
        static_cast<float>(static_cast<double>(session_data.speed_bytes) *
                           1000.0 / static_cast<double>(elapsed)) /
        1048576.0f;

    session_data.speed_bytes = 0;
    session_data.speed_ticks = now;
}

} // namespace mano::game::net
