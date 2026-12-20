#ifndef MANOTETE_GAME_NET_SESSION_H
#define MANOTETE_GAME_NET_SESSION_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/network/host.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/script/room_snapshot.h"

namespace manotete::game::data {
class library_index;
} // namespace manotete::game::data

namespace manotete::game::net {
class resource_store;
struct server_state;

/// `Serving` marks a host whose room is up although this machine never joined
/// it as a player, so nothing local is drawn and nobody waits for it.
enum class stage : std::uint8_t {
    Idle = 0,
    Connecting,
    Preview,
    Loading,
    Playing,
    Closed,
    Serving,
};

enum class loading_phase : std::uint8_t {
    StartServer = 0,
    Sync,
    Load,
    VoiceClone,
    Wait,
};

/// The steps the host walks through to bring the room up without blocking the
/// main thread.
enum class boot_step : std::uint8_t {
    BindServer = 0,
    PrepareRoles,
    Connect,
    WaitReady,
    VoiceClone,
    Done,
};

struct session_config {
    bool host = false;

    /// Runs the room without a local client, so this machine only hosts: no
    /// window needs the room, and the room never waits for it.
    bool serve_only = false;

    std::string room_name;
    int capacity = 0;
    std::string admin_password;
    std::uint16_t port = 0;
    bool voice_synthesis = false;
    bool voice_translation = false;
    assets::voice_backend voice_backend;
    bool host_roles = false;

    /// Hosts computer players; their brains run on the serving machine and
    /// read this provider configuration.
    bool bots = false;

    std::string bots_provider;
    std::string bots_model;
    std::string bots_key;

    std::size_t map_index = 0;
    std::string join_host;
    std::uint16_t join_port = 0;
};

using session_expression = play::expression;

using session_character = play::character;

using session_music = play::music;

using session_scene = play::scene;

using session_map = play::map;

using session_player = play::player;

struct owned_resource {
    std::array<std::uint8_t, hash_size> hash{};
    std::string rel;
    std::string path;

    /// The wire identity the room knows this file by, kept so a file that
    /// changed after it was offered can be re-offered as a new resource.
    std::uint8_t kind = 0;

    std::uint32_t owner = 0;
};

/// A resource queued for background hashing and upload offering.
struct offer_job {
    std::string rel;
    std::string path;
    resource_kind kind = resource_kind::CharacterJson;
    std::uint32_t owner = 0;
    bool ok = false;
    std::array<std::uint8_t, hash_size> hash{};
    std::uint32_t size = 0;
};

/// A resource file being read and re-verified on a worker in answer to the
/// server's upload request; only bytes that still hash to the requested digest
/// may be sent, so a file changed after it was offered never travels stale.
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

/// One room script this machine is adding through a snapshot it packed itself:
/// the name the room lists it under, the offered archive's relative and
/// absolute paths, and the counts the uploading row shows.
struct pending_script_upload {
    std::string name;
    std::string rel;
    std::string path;
    std::uint32_t scenes = 0;
    std::uint32_t lines = 0;

    /// False once the add was refused or its build failed; the archive path
    /// stays listed until session teardown so a worker still hashing it never
    /// loses its file.
    bool active = true;

    /// True once the worker finished packing and the room was sent the add.
    bool offered = false;
};

/// The result one worker produced while packing a room snapshot.
struct script_build_job {
    std::string name;
    std::string rel;
    std::string path;
    script::room_snapshot_status status = script::room_snapshot_status::Ok;
    std::string detail;
};

/// A ResourceNeed the server has not answered with data yet, kept with the
/// request time so a lost request is repeated quickly instead of stalling the
/// whole sync on a 5 s timeout.
struct pending_download {
    std::array<std::uint8_t, hash_size> hash{};
    std::uint64_t requested_ticks = 0;

    /// When this need was first sent, so one that still received nothing after
    /// the stall interval is reported once instead of on every retry.
    std::uint64_t first_requested_ticks = 0;

    bool stall_warned = false;
};

/// One computer player the admin window lists, as the server reports it.
struct bot_info {
    std::uint32_t player_id = 0;
    bot_status status = bot_status::WaitingSync;
    std::uint32_t context_tokens = 0;
    std::uint32_t cache_permille = 0;
    std::string character_name;

    /// True when the window has already received the whole conversation.
    bool log_complete = false;
};

/// One conversation line of a computer player; notice texts carry a
/// localization key instead of display text.
struct bot_log_entry {
    std::uint32_t player_id = 0;
    std::uint32_t ordinal = 0;
    bot_entry_kind kind = bot_entry_kind::Heard;
    std::string speaker;
    std::string text;
};

/// The float PCM of one utterance this client received, kept so the history
/// panel can replay it without asking the room to synthesize it again.
struct retained_voice {
    std::uint32_t utterance = 0;
    int sample_rate = 0;

    /// Set by the terminal voice chunk; a still-streaming utterance is not
    /// playable, because the history would cut it off.
    bool complete = false;

    /// Set once this utterance passed what a single clip may hold: the stream
    /// is then dropped instead of growing, because a synthesis service that
    /// never ends its delivery would otherwise fill the machine with PCM.
    bool capped = false;

    std::vector<float> samples;
};

/// One net session: a client socket, a host server when this machine hosts, and
/// the room state both sides share.
struct session : public play::room, public play::driver {
    session(core::state &game_state, const session_config &config);

    ~session() override;
    session(const session &) = delete;
    session &operator=(const session &) = delete;
    session(session &&) = delete;
    session &operator=(session &&) = delete;

    void update();
    void flush() const;

    bool request_role(const playable_role &role);

    bool request_observer();

    void send_chat(std::string_view text, data::tts_tone tone);
    void send_move(int scene);
    void send_teleport(std::uint32_t target);
    void send_stand(std::uint32_t target);
    void send_expression(std::uint32_t index);
    void send_admin_login(std::string_view password);
    void send_kick(std::uint32_t target);

    [[nodiscard]] bool can_speak() const override;

    [[nodiscard]] bool observer_mode() const override;

    [[nodiscard]] std::uint32_t
    cooldown_remaining(std::uint64_t now_ms) const override;

    void submit_chat(std::string_view text, data::tts_tone tone) override;
    void submit_preset(std::size_t index) override;
    void submit_move(int scene) override;
    void submit_stand(std::uint32_t target) override;
    void submit_expression(std::uint32_t index) override;
    void submit_teleport(std::uint32_t target) override;
    [[nodiscard]] bool admin_available() const override;
    void submit_admin_login(std::string_view password) override;
    void submit_kick(std::uint32_t target) override;

    [[nodiscard]] bool
    history_voice_available(std::uint32_t utterance) const override;

    void play_history_voice(std::uint32_t utterance) override;
    void stop_history_voice() override;
    [[nodiscard]] bool history_voice_playing() const override;

    [[nodiscard]] bool script_available() const override;
    [[nodiscard]] std::vector<std::string> script_library() const override;
    [[nodiscard]] std::vector<play::script_entry> script_added() const override;

    [[nodiscard]] std::vector<std::string>
    script_teleport_scenes() const override;

    [[nodiscard]] bool script_playing() const override;
    [[nodiscard]] std::string script_playing_name() const override;
    void submit_script_add(std::string_view name) override;
    void submit_script_remove(std::string_view name) override;

    void submit_script_play(std::string_view name,
                            std::optional<int> teleport_scene) override;

    void submit_script_stop() override;

    [[nodiscard]] std::uint64_t script_feedback_generation() const override;
    [[nodiscard]] std::string script_feedback_text() const override;

    /// The error that closed the session, already localized.
    [[nodiscard]] std::string_view error_text() const;

    core::state *game = nullptr;

    bool host = false;

    /// Serves the room without a local client, so no window waits for it.
    bool serve_only = false;

    std::size_t map_index = 0;

    std::unique_ptr<engine::network::host> server;
    std::unique_ptr<engine::network::host> client;
    std::unique_ptr<struct server_state> server_state;

    bool server_started = false;
    bool client_connected = false;
    std::uint64_t connect_started = 0;

    std::uint16_t listen_port = 0;

    std::string join_host;
    std::uint16_t join_port = 0;

    boot_step boot = boot_step::BindServer;

    /// Filled by the boot hashing workers, consumed when the server starts.
    boot_digests digests;

    std::size_t boot_hash_total = 0;
    std::size_t boot_hash_done = 0;

    std::vector<std::string> boot_hash_paths;

    /// Guards `boot_done`; the workers push, the main thread drains.
    std::mutex boot_mutex;

    std::deque<std::shared_ptr<boot_hash_slot>> boot_done;

    std::string error;

    std::unique_ptr<resource_store> resources;
    std::vector<owned_resource> owned;

    /// Rows of `owned` remembered from the last lookup, the way the mirror
    /// index tracks the catalog: every catalog line and every upload request
    /// asks this table one question, and a scan per question made a catalog
    /// burst quadratic. The table is only ever appended to, so a recording
    /// cannot shift out of place; the rel key stays exact, and a remembered
    /// digest may name any row of the same content, because byte-identical
    /// rows serve identically.
    mutable std::unordered_map<std::string, std::size_t> owned_rel_rows;

    mutable std::unordered_map<std::string, std::size_t> owned_hash_rows;

    /// Matches the room's catalog against this machine's libraries, so a manual
    /// import is never downloaded a second time.
    std::unique_ptr<data::library_index> library;

    bool library_resolved = false;

    /// Entry count of the last library match, so catalog entries that arrive
    /// after the index finished are matched against it too.
    std::size_t resolved_entries = 0;

    /// The served room's catalog is mirrored in chunks, not on every frame.
    std::size_t mirror_entries = 0;

    std::uint64_t mirror_ticks = 0;

    /// The store row every served catalog row was already mirrored into, keyed
    /// by the owner and the name the store indexes by; a scan then adds only
    /// what the store does not hold yet instead of replaying the whole catalog
    /// against its linear lookup. A recorded index is consulted only while the
    /// store still holds exactly that row, because a removed owner's entries
    /// shift every later one.
    std::unordered_map<std::uint32_t,
                       std::unordered_map<std::string, std::size_t>>
        mirror_index;

    assets::voice_backend voice_backend;

    /// The room supplies the role list instead of this machine.
    bool host_characters = false;

    /// This machine provides the room's role list.
    bool host_roles = false;

    /// The room was created with computer players allowed, so the host's
    /// server wires their brains up; reported to clients by the Welcome
    /// message as `bots_enabled`.
    bool bots_allowed = false;

    std::string bots_provider;
    std::string bots_model;
    std::string bots_key;

    /// The room was created with computer players allowed, so an admin may
    /// open their window; reported by the Welcome message.
    bool bots_enabled = false;

    std::unique_ptr<assets::voice> voice;

    std::uint64_t voice_started = 0;

    /// Recently received PCM of the utterances this client's own history shows;
    /// the oldest utterance drops first, and one that dropped shows a disabled
    /// button.
    std::deque<retained_voice> retained_voices;

    std::size_t retained_voice_size = 0;

    /// The history utterance this client is replaying. Its clip lives under a
    /// token nothing else uses, so stopping it never cuts the room's voices.
    play::history_voice_playback history_voice;

    std::string admin_password;
    playable_role claim;
    bool claim_requested = false;

    bool observer_requested = false;

    std::array<std::uint8_t, hash_size> thumbnail_hash{};
    bool has_thumbnail_hash = false;
    std::string thumbnail_path;

    bool thumbnail_warned = false;
    bool welcome_received = false;

    /// The local player clicked into the room, so the server counts it from now
    /// on; kept apart from the sent flag because the join message must wait for
    /// the Welcome that carries this client's player id.
    bool joined = false;

    bool join_sent = false;
    bool catalog_complete = false;
    bool claim_sent = false;
    bool uploads_done = false;
    bool ready_sent = false;
    bool enter_accepted = false;
    std::int32_t spawn_scene = 0;

    /// The wait reason the host last reported, so the loading screen can name
    /// what it waits for and who blocks it.
    accept_wait wait_reason = accept_wait::None;

    std::uint32_t wait_player = 0;
    std::uint32_t wait_missing = 0;
    bool wait_status_received = false;

    bool manifest_sent = false;
    bool manifest_started = false;
    bool map_offered = false;
    bool character_offered = false;
    bool prepared_offered = false;
    std::uint32_t offers_sent = 0;
    std::unique_ptr<engine::core::task_pool> hashes;

    /// Guards `offer_done`; the workers push, the main thread drains.
    std::mutex offer_mutex;

    std::deque<std::shared_ptr<offer_job>> offer_done;

    /// A FIFO drained one job at a time while the manifest is in flight, so a
    /// queue of a whole library never moves its survivors on every pop.
    std::deque<offer_job> offer_queue;

    std::vector<std::shared_ptr<offer_job>> offer_running;
    std::uint32_t last_reported_missing = 0;

    /// Set when a catalog packet changes what this peer owns. A peer whose
    /// missing count stays at zero still has to report after a new script is
    /// published, because the room only advances that script's sync state on a
    /// CatalogState received after the publish.
    bool catalog_state_dirty = false;

    /// Kept so a recorder started when the play screen opens can still write
    /// the entry state.
    message_room_state last_room_state{};

    /// Host-authoritative global playlist ordinal; snapshots carry it too, so a
    /// player joining mid-session starts on the current track.
    std::uint32_t global_music_index = no_music_index;

    bool room_state_seen = false;

    stage current_stage = stage::Idle;

    loading_phase loading_step = loading_phase::StartServer;
    float progress_shown = 0.0F;
    float progress_target = 0.0F;
    std::uint64_t last_ticks = 0;
    float delta_time = 0.0F;
    std::string loading_title;
    std::string loading_detail;

    /// The optional resource-sync progress line shown during the wait phase
    /// while transfers are still active; empty otherwise.
    std::string loading_sync_detail;

    /// Already localized and formatted; empty while nothing failed. The room
    /// still runs, because an unusable voice only silences one character.
    std::string loading_error;

    /// Resources the room announced it can serve but has not started sending
    /// yet; several may wait at once, so one slow file never idles the sync.
    std::vector<pending_download> pending_downloads;

    std::uint32_t upload_index = 0;
    std::uint32_t upload_chunk_count = 0;
    std::vector<std::uint8_t> upload_data;
    std::array<std::uint8_t, hash_size> upload_hash{};

    /// One request at a time, so a later verification never overtakes an
    /// earlier one.
    bool upload_loading = false;

    std::mutex upload_mutex;
    std::deque<std::shared_ptr<upload_job>> upload_done;

    std::uint64_t speed_ticks = 0;

    /// Bytes taken in during the current speed window, kept apart from the
    /// upload side so the loading screen reports the direction actually
    /// carrying data instead of their sum.
    std::uint64_t speed_received_bytes = 0;

    std::uint64_t speed_sent_bytes = 0;
    float sync_speed = 0.0F;

    std::uint32_t load_task = 0;
    std::uint32_t load_tasks = 0;

    /// The room's voice sample paths already queued with the voice worker.
    std::vector<std::string> voice_prep_paths;

    bool chat_pending = false;
    std::uint64_t chat_sent_ticks = 0;

    /// The computer players and their conversations the server pushes to the
    /// admin windows; empty when the room runs without bots.
    std::vector<bot_info> bots;

    std::vector<bot_log_entry> bot_log;

    /// The local character the add window last offered a bot from; the room's
    /// acceptance then publishes this machine's files for it the way a claim
    /// does, and any outcome clears it.
    std::string bot_offer_pending;

    /// The outcome of the last add the room answered; the window shows the
    /// acceptance or the localized refusal once and then clears the pair.
    bool bot_result_seen = false;

    bot_add_reason bot_result = bot_add_reason::None;

    std::vector<playable_role> role_catalog;

    /// The room's script list as the server last sent it; empty before the
    /// first list arrives or while the room holds no scripts.
    std::vector<message_script_entry> room_scripts;

    /// Snapshot archives packed by this session: listed as uploading rows
    /// until the room confirms them, and kept until session teardown so the
    /// server can still pull the archive it was offered.
    std::vector<pending_script_upload> pending_script_uploads;

    /// Worker-built snapshots the main thread has not drained yet.
    std::mutex script_build_mutex;

    std::deque<std::shared_ptr<script_build_job>> script_build_done;

    /// The newest non-fatal script outcome, shown in the script window: a
    /// localization key and a sequence that advances on every new outcome.
    std::uint64_t script_feedback_seq = 0;

    std::string script_feedback_key;
};

/// Queues a reliable client message to the server.
void client_send(session &session, msg type, const void *data,
                 std::size_t size);

/// Closes the session with a localized error message.
void set_error(session &session_data, std::string_view key);

/// Advances the session's boot sequence by one non-blocking step.
void advance_boot(session &session);

float boot_progress(const session &session);

std::string_view boot_detail_key(const session &session);

void apply_room_state(session &session, const message_room_state &state);

void apply_global_music(session &session, std::uint32_t index);

/// Publishes the host's change to the room and its own recorder.
void broadcast_global_music(session &session, std::uint32_t index);

void handle_chat(session &session, const message_chat &chat);

/// Keeps one decoded voice chunk for later history playback; the terminal chunk
/// marks the utterance complete and therefore playable. False when the
/// utterance passed its own budget, so the caller stops sounding a stream that
/// is no longer being kept either.
bool retain_voice_chunk(session &session_data, std::uint32_t utterance,
                        std::span<const float> samples, int sample_rate,
                        bool last);

/// Adds one computer player from the admin window: the claim mirrors a
/// joining player's claim, and for a room without its own role list the
/// character comes from the asking machine's library.
void send_bot_add(session &session, const message_claim &claim);

/// Asks the room for the current computer players and their conversations.
void send_bot_list_request(session &session);

/// Asks the room for `count` older conversation lines of one computer player;
/// the newest loaded ordinal is the one the window has already read.
void send_bot_history_request(session &session,
                              const play::bot_history_ref &request);

void handle_bot_list(session &session, const message_bot_list &list);

void handle_bot_state(session &session, const message_bot_state &bot);

void handle_bot_entry(session &session, const message_bot_entry &entry);

void handle_bot_result(session &session, const message_bot_result &result);

void handle_chat_rejected(session &session,
                          const message_chat_rejected &rejected);

void restore_history(session &session, const message_history_line *lines,
                     std::size_t count);

void handle_net_event(session &session, bool from_server,
                      engine::network::event_kind kind, std::uint32_t peer,
                      std::uint32_t type, const void *data, std::size_t size);

void queue_manifest(session &session);

/// Sends the role claim the local player asked for, as soon as the server has
/// given this client an id.
void try_send_claim(session &session);

std::uint32_t self_resource_owner(const session &session);

void refresh_role_previews(session &session);

void pump_offers(session &session);

/// Starts packing one script of this machine's library into a snapshot and
/// adding it to the room; a missing script, refusal or failed pack becomes
/// script feedback instead of an error that closes the room.
void submit_room_script_add(session &session_data, std::string_view name);

/// Drains worker-built snapshots: a finished archive is sent to the room as a
/// script add and queued for offering, a failed one becomes feedback.
void pump_script_uploads(session &session_data);

/// Applies the full script list the room broadcasts after any change.
void apply_room_script_list(session &session_data,
                            const message_script_list &list);

/// Applies the answer to one admin script action this client sent.
void apply_room_script_result(session &session_data,
                              const message_script_result &result);

/// Records one non-fatal script outcome for the window to show.
void set_script_feedback(session &session_data, std::string_view key);

/// Removes the snapshot archives this session still keeps; called after the
/// hash workers have been joined.
void clear_script_uploads(session &session_data);

owned_resource *owned_add(session &session, engine::core::const_byte_span hash,
                          std::string_view rel, std::string_view path,
                          resource_kind kind, std::uint32_t owner);

/// Points every unresolved catalog entry at a manual import whose content
/// matches, once the library index is complete.
void resolve_library_entries(session &session);

/// Verified bytes go out; a file that changed since it was offered is
/// re-offered instead of sending bytes that no longer match the catalog.
void pump_upload_request(session &session);

const owned_resource *owned_find_hash(const session &session,
                                      engine::core::const_byte_span hash);

const owned_resource *owned_find_rel(const session &session,
                                     std::string_view rel);

void release_character(session &session, session_player &player);

/// The cached file path of a resource, or an empty view when the room does
/// not hold the file yet. The view borrows from the session, so it stays
/// valid only as long as the session does.
std::string_view resource_path(const session &session, std::uint32_t owner,
                               std::string_view rel);

void map_clear(session_map &map);

void refresh_runtime(session &session);

/// Keeps a served room's own copy of its players, roles and resources current,
/// so the host can gate, load and voice them without a local client.
void serve_room(session &session);

void send_upload_chunks(session &session);

/// Asks the room for every resource it announced as ready that fits in the
/// transfer window, so the next file starts as soon as one finishes.
void request_downloads(session &session, bool preview_only);

/// Whether any resource is being downloaded or awaited right now.
bool download_active(const session &session);

/// The first entry whose chunks are arriving, or -1.
/// The first entry whose chunks are arriving; empty when none is.
std::optional<int> active_download_index(const session &session);

void report_catalog_state(session &session);

void run_load_task(session &session);

void update_progress(session &session);

void update_speed(session &session, std::uint64_t now);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_H
