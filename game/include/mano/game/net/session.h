#pragma once

#include <array>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/network/host.h"

#include "mano/game/assets/voice.h"
#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/play/driver.h"
#include "mano/game/play/room.h"

#include "mano/game/net/boot_digests.h"
#include "mano/game/net/roles.h"

namespace mano::game::data {
class library_index;
} // namespace mano::game::data

namespace mano::game::net {

class resource_store;
struct server_state;

/** `Serving` marks a host whose room is up although this machine never joined
    it as a player, so nothing local is drawn and nobody waits for it. */
enum class stage {
    Idle = 0,
    Connecting,
    Preview,
    Loading,
    Playing,
    Closed,
    Serving
};

enum class loading_phase { StartServer = 0, Sync, Load, Voiceprint, Wait };

/** The steps the host walks through to bring the room up without blocking the
    main thread. */
enum class boot_step {
    BindServer = 0,
    PrepareRoles,
    Connect,
    WaitReady,
    VoiceClone,
    Done
};

struct session_config {
    bool host = false;

    /** Runs the room without a local client, so this machine only hosts: no
        window needs the room, and the room never waits for it. */
    bool serve_only = false;

    std::string room_name;
    int capacity = 0;
    std::string admin_password;
    std::uint16_t port = 0;
    bool voice_synthesis = false;
    bool voice_translation = false;
    assets::voice_backend voice_backend;
    bool host_roles = false;
    std::size_t map_index = 0;
    std::string join_host;
    std::uint16_t join_port = 0;
};

using session_expression = play::expression;

using session_character = play::character;

/** A music track resolved to a cached local path. */
using session_music = play::music;

using session_scene = play::scene;

using session_map = play::map;

using session_player = play::player;

/** One already-localized, already-formatted notice for the top of the screen.
 */
using notice_event = play::notice;

using history_entry = play::history_line;

/** The standing group whose sprites stay on screen, frozen when somebody
    speaks. */
using shown_group = play::shown;

/** The voice work stage the room last reported, with its scene. */
using session_voice_status = play::voice_status;

struct owned_resource {
    std::array<std::uint8_t, hash_size> hash{};
    std::string rel;
    std::string path;

    /** The wire identity the room knows this file by, kept so a file that
        changed after it was offered can be re-offered as a new resource. */
    std::uint8_t kind = 0;

    std::uint32_t owner = 0;
};

/** A resource queued for background hashing and upload offering. */
struct offer_job {
    std::string rel;
    std::string path;
    std::uint8_t kind = 0;
    std::uint32_t owner = 0;
    bool ok = false;
    std::array<std::uint8_t, hash_size> hash{};
    std::uint32_t size = 0;
};

/** A resource file being read and re-verified on a worker in answer to the
    server's upload request; only bytes that still hash to the requested digest
    may be sent, so a file changed after it was offered never travels stale. */
struct upload_job {
    std::string rel;
    std::string path;
    std::uint8_t kind = 0;
    std::uint32_t owner = 0;
    std::array<std::uint8_t, hash_size> requested{};
    std::array<std::uint8_t, hash_size> digest{};
    std::vector<std::uint8_t> data;
    bool read = false;
};

struct session : public play::room, public play::driver {
    /** Creates the session; the first update begins bringing it up. */
    session(core::state &game_state, const session_config &config);

    ~session();

    void update();
    void flush();

    /** Claims a role: sends it to the server and starts its resource sync. */
    bool request_role(const playable_role &role);

    /** Joins the room without a character, watching as an observer. */
    bool request_observer();

    void send_chat(const std::string &text);
    void send_move(int scene);
    void send_teleport(std::uint32_t target);
    void send_stand(std::uint32_t target);
    void send_expression(std::uint32_t index);
    void send_admin_login(const std::string &password);
    void send_kick(std::uint32_t target);

    bool can_speak() const override;

    bool observer_mode() const override;
    std::uint32_t cooldown_remaining(std::uint64_t now_ms) const override;
    void submit_chat(std::string_view text) override;
    void submit_move(int scene) override;
    void submit_stand(std::uint32_t target) override;
    void submit_expression(std::uint32_t index) override;
    void submit_teleport(std::uint32_t target) override;
    bool admin_available() const override;
    void submit_admin_login(std::string_view password) override;
    void submit_kick(std::uint32_t target) override;

    /** Returns the error that closed the session, in the current language. */
    const char *error_text() const;

    core::state *game = nullptr;

    bool host = false;

    /** This machine serves the room without playing in it. */
    bool serve_only = false;

    std::size_t map_index = 0;

    std::unique_ptr<engine::network::host> server;
    std::unique_ptr<engine::network::host> client;
    std::unique_ptr<struct server_state> server_state;

    bool server_started = false;
    bool client_connected = false;
    std::uint64_t connect_started = 0;

    /** The UDP port the host binds when its boot reaches that step. */
    std::uint16_t listen_port = 0;

    std::string join_host;
    std::uint16_t join_port = 0;

    /** The current step of the host's non-blocking boot sequence. */
    boot_step boot = boot_step::BindServer;

    /** Digests collected while booting, consumed when the server starts. */
    boot_digests digests;

    std::size_t boot_hash_total = 0;
    std::size_t boot_hash_done = 0;

    /** The paths already handed to the boot hashing workers. */
    std::vector<std::string> boot_hash_paths;

    /** Guards the finished boot hashing slots. */
    std::mutex boot_mutex;

    std::deque<std::shared_ptr<boot_hash_slot>> boot_done;

    bool connect_failed = false;
    std::string error;

    std::unique_ptr<resource_store> resources;
    std::vector<owned_resource> owned;

    /** Matches the room's catalog against this machine's own map and character
        libraries, so a manual import is never downloaded a second time. */
    std::unique_ptr<data::library_index> library;

    /** The catalog was already matched against the finished library index. */
    bool library_resolved = false;

    /** The catalog size and time of the last mirror into `resources`; a served
        room copies the catalog in chunks rather than on every frame. */
    std::size_t mirror_entries = 0;

    std::uint64_t mirror_ticks = 0;

    /** The backend serving each voice stage. */
    assets::voice_backend voice_backend;

    /** The room supplies the role list instead of this machine. */
    bool host_characters = false;

    /** This machine provides the room's role list. */
    bool host_roles = false;

    std::unique_ptr<assets::voice> voice;

    /** When the host's voice worker started loading its models. */
    std::uint64_t voice_started = 0;

    std::string admin_password;
    playable_role claim;
    bool claim_requested = false;

    /** The local player asked to watch instead of claiming a role. */
    bool observer_requested = false;

    std::array<std::uint8_t, hash_size> thumbnail_hash{};
    bool has_thumbnail_hash = false;
    std::string thumbnail_path;

    /** Set once the log has reported the room's thumbnail never arriving. */
    bool thumbnail_warned = false;

    bool welcome_received = false;

    /** The local player clicked into the room, so the server counts it from
        now on. Kept apart from the sent flag because the join message must wait
        for the Welcome that carries this client's player id. */
    bool joined = false;

    /** The join message has gone out; only then does the server list this
        player. */
    bool join_sent = false;

    bool catalog_complete = false;
    bool claim_sent = false;
    bool uploads_done = false;
    bool ready_sent = false;
    bool enter_accepted = false;
    std::int32_t spawn_scene = 0;

    /** The explicit wait reason the host last reported for this client, so the
        loading screen can name what it waits for and who blocks it. */
    accept_wait wait_reason = accept_wait::None;

    std::uint32_t wait_player = 0;
    std::uint32_t wait_missing = 0;
    bool wait_status_received = false;

    bool manifest_sent = false;
    bool manifest_started = false;
    bool map_offered = false;
    bool character_offered = false;

    /** The room's whole role list has been published by this machine. */
    bool prepared_offered = false;

    std::uint32_t offers_sent = 0;
    std::unique_ptr<engine::core::task_pool> hashes;

    /** Guards the finished hashing jobs deposited by the workers. */
    std::mutex offer_mutex;

    std::deque<std::shared_ptr<offer_job>> offer_done;
    std::vector<offer_job> offer_queue;
    std::vector<std::shared_ptr<offer_job>> offer_running;
    std::uint32_t last_reported_missing = 0;

    /** The newest room snapshot, kept so a recorder started when the play
        screen opens can still write the entry state. */
    message_room_state last_room_state{};

    /** Host-authoritative global playlist ordinal; also carried by snapshots
        so a player joining mid-session starts on the current track. */
    std::uint32_t global_music_index = no_music_index;

    bool room_state_seen = false;

    stage current_stage = stage::Idle;

    loading_phase loading_step = loading_phase::StartServer;
    float progress_shown = 0.0f;
    float progress_target = 0.0f;
    std::uint64_t last_ticks = 0;
    float delta_time = 0.0f;
    std::string loading_title;
    std::string loading_detail;

    /** The voice failure the loading screen shows under the detail while it
        prepares voices, already localized and formatted; empty while nothing
        failed. The room still runs: an unusable voice only silences one
        character. */
    std::string loading_error;

    std::string sync_label;

    int download_index = -1;

    /** When the pending download last made progress; past the timeout with
        none, the request expires and is reported to the log. */
    std::uint64_t download_progress_ticks = 0;

    std::uint32_t upload_index = 0;
    std::uint32_t upload_chunk_count = 0;
    std::vector<std::uint8_t> upload_data;
    std::array<std::uint8_t, hash_size> upload_hash{};

    /** The upload answer a worker is still reading, so one request at a time
        keeps its verification from being overtaken. */
    bool upload_loading = false;

    std::mutex upload_mutex;
    std::deque<std::shared_ptr<upload_job>> upload_done;

    std::uint64_t speed_ticks = 0;
    std::uint64_t speed_bytes = 0;
    float sync_speed = 0.0f;

    std::uint32_t load_task = 0;
    std::uint32_t load_tasks = 0;

    /** The room's voice sample paths already queued with the voice worker. */
    std::vector<std::string> voice_prep_paths;

    bool chat_pending = false;
    std::uint64_t chat_sent_ticks = 0;

    /** The roles the room offers. Empty until the room has listed them. */
    std::vector<playable_role> role_catalog;
};

/** Queues a reliable client message to the server. */
void client_send(session &session, msg type, const void *data,
                 std::size_t size);

/** Closes the session with a localized error message. */
void set_error(session &session, std::string_view message);

/** Advances the session's boot sequence by one non-blocking step. */
void advance_boot(session &session);

/** The loading progress of the current boot step. */
float boot_progress(const session &session);

/** The localized-detail key for the current boot step. */
std::string_view boot_detail_key(const session &session);

/** Applies a room state snapshot to the player list. */
void apply_room_state(session &session, const message_room_state &state);

/** Applies one global music change, recording it when a recorder is active. */
void apply_global_music(session &session, std::uint32_t index);

/** Publishes the host's change to the room and its own recorder. */
void broadcast_global_music(session &session, std::uint32_t index);

/** Updates the dialog and history for an incoming chat message. */
void handle_chat(session &session, const message_chat &chat);

/** Shows the room's refusal to the player whose message it was. */
void handle_chat_rejected(session &session,
                          const message_chat_rejected &rejected);

/** Appends the lines a unique role kept for its new player. */
void restore_history(session &session, const message_history_line *lines,
                     std::size_t count);

/** Handles a network event for either the server or the client socket. */
void handle_net_event(session &session, bool from_server,
                      engine::network::event_kind kind, std::uint32_t peer,
                      std::uint32_t type, const void *data, std::size_t size);

/** Queues the resources this client can provide and offers them as they hash.
 */
void queue_manifest(session &session);

/** Sends the role claim the local player asked for, as soon as the server has
    given this client an id. */
void try_send_claim(session &session);

/** The peer whose machine provides this client's own character resources. */
std::uint32_t self_resource_owner(const session &session);

/** Points every room role card at its sprite once the sprite is cached. */
void refresh_role_previews(session &session);

/** Advances the background hashing of the queued resources. */
void pump_offers(session &session);

/** Registers an owned resource and returns its entry. */
owned_resource *owned_add(session &session, const std::uint8_t hash[hash_size],
                          const char *rel, const char *path, std::uint8_t kind,
                          std::uint32_t owner);

/** Points every unresolved catalog entry at a manual import whose content
    matches, once the library index is complete. */
void resolve_library_entries(session &session);

/** Collects the upload answers the workers finished: verified bytes go out,
    and a file that changed since it was offered is re-offered instead. */
void pump_upload_request(session &session);

/** Finds an owned resource by hash. */
const owned_resource *owned_find_hash(const session &session,
                                      const std::uint8_t hash[hash_size]);

/** Finds an owned resource by relative path. */
const owned_resource *owned_find_rel(const session &session,
                                     const std::string &rel);

/** Releases the loaded character resources of a player. */
void release_character(session &session, session_player &player);

/** Returns the local path of a resource if it is available. */
const char *resource_path(const session &session, std::uint32_t owner,
                          const std::string &rel);

/** Releases the loaded runtime map. */
void map_clear(session_map &map);

/** Loads any runtime resources that became available. */
void refresh_runtime(session &session);

/** Keeps a served room's own copy of its players, roles and resources current,
    so the host can gate, load and voice them without a local client. */
void serve_room(session &session);

/** Sends the pending resource upload in chunks. */
void send_upload_chunks(session &session);

/** Requests the next missing resource download. */
void request_download(session &session);

/** Requests the next missing download; with `preview_only` it stops at the
    map thumbnail and the role cards' sprites. */
void request_download_ex(session &session, bool preview_only);

/** Reports the missing resource count to the server. */
void report_catalog_state(session &session);

/** Advances one step of the load task queue. */
void run_load_task(session &session);

/** Recomputes loading progress and its displayed text. */
void update_progress(session &session);

/** Updates the smoothed sync speed. */
void update_speed(session &session, std::uint64_t now);

} // namespace mano::game::net
