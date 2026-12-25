#ifndef MANOTETE_GAME_NET_SESSION_CONTEXT_H
#define MANOTETE_GAME_NET_SESSION_CONTEXT_H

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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/script/room_snapshot.h"

namespace manotete::game::data {
class library_index;
} // namespace manotete::game::data

namespace manotete::game::net {
class resource_store;
class server_state;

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

/// One item image being prepared on a worker: the operator's source file and
/// the WebP output path it is normalized into before upload offering.
struct item_image_job {
    std::string source;
    std::string path;
    bool ok = false;
    std::array<std::uint8_t, item::hash_size> hash{};
    std::uint32_t size = 0;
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

/// The shared internal data block of a live network session, owned by
/// session::impl and used by its composed subcomponents.
struct session_context {
    /// The shared room model owned by session::room_view().
    play::room *room = nullptr;

    core::game *game = nullptr;

    std::size_t map_index = 0;

    std::unique_ptr<engine::network::host> server;

    std::unique_ptr<engine::network::host> client;

    std::unique_ptr<class server_state> server_state;

    std::uint64_t connect_started = 0;

    std::size_t boot_hash_total = 0;

    std::size_t boot_hash_done = 0;

    std::unique_ptr<resource_store> resources;

    /// Matches the room's catalog against this machine's libraries, so a manual
    /// import is never downloaded a second time.
    std::unique_ptr<data::library_index> library;

    /// Entry count of the last library match, so catalog entries that arrive
    /// after the index finished are matched against it too.
    std::size_t resolved_entries = 0;

    /// The served room's catalog is mirrored in chunks, not on every frame.
    std::size_t mirror_entries = 0;

    std::uint64_t mirror_ticks = 0;

    std::unique_ptr<assets::voice> voice;

    std::uint64_t voice_started = 0;

    std::size_t retained_voice_size = 0;

    std::unique_ptr<engine::core::task_pool> hashes;

    std::uint64_t last_ticks = 0;

    std::uint64_t speed_ticks = 0;

    /// Bytes taken in during the current speed window, kept apart from the
    /// upload side so the loading screen reports the direction actually
    /// carrying data instead of their sum.
    std::uint64_t speed_received_bytes = 0;

    std::uint64_t speed_sent_bytes = 0;

    std::uint64_t chat_sent_ticks = 0;

    /// The newest non-fatal script outcome, shown in the script window: a
    /// localization key and a sequence that advances on every new outcome.
    std::uint64_t script_feedback_seq = 0;

    /// The history utterance this client is replaying. Its clip lives under a
    /// token nothing else uses, so stopping it never cuts the room's voices.
    play::history_voice_playback history_voice;

    std::vector<std::string> boot_hash_paths;

    std::vector<owned_resource> owned;

    std::vector<std::shared_ptr<offer_job>> offer_running;

    /// Resources the room announced it can serve but has not started sending
    /// yet; several may wait at once, so one slow file never idles the sync.
    std::vector<pending_download> pending_downloads;

    std::vector<std::uint8_t> upload_data;

    /// The room's voice sample paths already queued with the voice worker.
    std::vector<std::string> voice_prep_paths;

    /// The computer players and their conversations the server pushes to the
    /// admin windows; empty when the room runs without bots.
    std::vector<bot_info> bots;

    std::vector<bot_log_entry> bot_log;

    std::vector<playable_role> role_catalog;

    /// The committed item list's generation and the two-phase admin draft the
    /// room is waiting for every joined client to confirm. The draft stays out
    /// of the room model until the server commits it; the committed list lives
    /// in the shared room so the play screen draws from one place.
    std::uint32_t item_generation = 0;

    std::uint32_t pending_item_generation = 0;

    std::vector<item::definition> pending_items;

    /// The pending generation this client already confirmed, so a repeated
    /// packet never sends the same confirmation twice.
    std::uint32_t item_confirmed_generation = 0;

    /// The newest item outcome the server reported here, kept for the item
    /// screen with a sequence that advances on every result.
    std::uint64_t item_feedback_seq = 0;

    std::string item_feedback_key;

    /// The admin request the newest outcome answers and the item it changed, so
    /// the item screen closes only the dialog that request belongs to.
    item::admin_action item_feedback_action = item::admin_action::Action;

    std::uint32_t item_feedback_item = 0;

    /// Item image preparations still running on a worker, so the editor keeps
    /// its Save control disabled until the newest image is really offered.
    std::size_t item_image_in_flight = 0;

    /// The newest prepared item image, with a sequence that advances on every
    /// finished preparation, so the item screen can attach it to a definition.
    item::image_upload item_image_latest;

    /// Worker-finished item image preparations waiting to be offered.
    std::mutex item_image_mutex;

    std::deque<std::shared_ptr<item_image_job>> item_image_done;

    /// Item image output files this session created, removed at teardown once
    /// no upload can still read them.
    std::vector<std::string> item_image_paths;

    /// The room's script list as the server last sent it; empty before the
    /// first list arrives or while the room holds no scripts.
    std::vector<message_script_entry> room_scripts;

    /// Snapshot archives packed by this session: listed as uploading rows
    /// until the room confirms them, and kept until session teardown so the
    /// server can still pull the archive it was offered.
    std::vector<pending_script_upload> pending_script_uploads;

    std::string join_host;

    std::deque<std::shared_ptr<boot_hash_slot>> boot_done;

    std::string error;

    std::string bots_provider;

    std::string bots_model;

    std::string bots_key;

    /// Recently received PCM of the utterances this client's own history shows;
    /// the oldest utterance drops first, and one that dropped shows a disabled
    /// button.
    std::deque<retained_voice> retained_voices;

    std::string admin_password;

    std::string thumbnail_path;

    std::deque<std::shared_ptr<offer_job>> offer_done;

    /// A FIFO drained one job at a time while the manifest is in flight, so a
    /// queue of a whole library never moves its survivors on every pop.
    std::deque<offer_job> offer_queue;

    std::string loading_title;

    std::string loading_detail;

    /// The optional resource-sync progress line shown during the wait phase
    /// while transfers are still active; empty otherwise.
    std::string loading_sync_detail;

    /// Already localized and formatted; empty while nothing failed. The room
    /// still runs, because an unusable voice only silences one character.
    std::string loading_error;

    std::deque<std::shared_ptr<upload_job>> upload_done;

    /// The local character the add window last offered a bot from; the room's
    /// acceptance then publishes this machine's files for it the way a claim
    /// does, and any outcome clears it.
    std::string bot_offer_pending;

    std::deque<std::shared_ptr<script_build_job>> script_build_done;

    std::string script_feedback_key;

    /// Filled by the boot hashing workers, consumed when the server starts.
    boot_digests digests;

    /// Guards `boot_done`; the workers push, the main thread drains.
    std::mutex boot_mutex;

    /// Rows of `owned` remembered from the last lookup, the way the mirror
    /// index tracks the catalog: every catalog line and every upload request
    /// asks this table one question, and a scan per question made a catalog
    /// burst quadratic. The table is only ever appended to, so a recording
    /// cannot shift out of place; the rel key stays exact, and a remembered
    /// digest may name any row of the same content, because byte-identical
    /// rows serve identically.
    mutable std::unordered_map<std::string, std::size_t> owned_rel_rows;

    mutable std::unordered_map<std::string, std::size_t> owned_hash_rows;

    /// The store row every served catalog row was already mirrored into, keyed
    /// by the owner and the name the store indexes by; a scan then adds only
    /// what the store does not hold yet instead of replaying the whole catalog
    /// against its linear lookup. A recorded index is consulted only while the
    /// store still holds exactly that row, because a removed owner's entries
    /// shift every later one.
    std::unordered_map<std::uint32_t,
                       std::unordered_map<std::string, std::size_t>>
        mirror_index;

    /// Guards `offer_done`; the workers push, the main thread drains.
    std::mutex offer_mutex;

    std::mutex upload_mutex;

    /// Worker-built snapshots the main thread has not drained yet.
    std::mutex script_build_mutex;

    playable_role claim;

    assets::voice_backend voice_backend;

    std::int32_t spawn_scene = 0;

    std::uint32_t wait_player = 0;

    std::uint32_t wait_missing = 0;

    std::uint32_t offers_sent = 0;

    std::uint32_t last_reported_missing = 0;

    /// Host-authoritative global playlist ordinal; snapshots carry it too, so a
    /// player joining mid-session starts on the current track.
    std::uint32_t global_music_index = no_music_index;

    float progress_shown = 0.0F;

    float progress_target = 0.0F;

    float delta_time = 0.0F;

    std::uint32_t upload_index = 0;

    std::uint32_t upload_chunk_count = 0;

    float sync_speed = 0.0F;

    std::uint32_t load_task = 0;

    std::uint32_t load_tasks = 0;

    /// Kept so a recorder started when the play screen opens can still write
    /// the entry state.
    message_room_state last_room_state{};

    std::uint16_t listen_port = 0;

    std::uint16_t join_port = 0;

    bool host = false;

    /// Serves the room without a local client, so no window waits for it.
    bool serve_only = false;

    bool server_started = false;

    bool client_connected = false;

    boot_step boot = boot_step::BindServer;

    bool library_resolved = false;

    /// The room supplies the role list instead of this machine.
    bool host_characters = false;

    /// This machine provides the room's role list.
    bool host_roles = false;

    /// The room was created with computer players allowed, so the host's
    /// server wires their brains up; reported to clients by the Welcome
    /// message as `bots_enabled`.
    bool bots_allowed = false;

    /// The room was created with computer players allowed, so an admin may
    /// open their window; reported by the Welcome message.
    bool bots_enabled = false;

    bool claim_requested = false;

    bool observer_requested = false;

    bool has_thumbnail_hash = false;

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

    /// The wait reason the host last reported, so the loading screen can name
    /// what it waits for and who blocks it.
    accept_wait wait_reason = accept_wait::None;

    bool wait_status_received = false;

    bool manifest_sent = false;

    bool manifest_started = false;

    bool map_offered = false;

    bool character_offered = false;

    bool prepared_offered = false;

    /// True once this client asked the room for its committed item list after
    /// entering, so the request is not repeated every frame.
    bool item_list_requested = false;

    /// True while the server waits for this client to confirm a pending draft.
    bool item_pending_active = false;

    /// The last confirmation send failed or none was needed yet; kept apart
    /// from the pending generation because a generation of zero is valid.
    bool item_feedback_ok = false;

    /// Set when a catalog packet changes what this peer owns. A peer whose
    /// missing count stays at zero still has to report after a new script is
    /// published, because the room only advances that script's sync state on a
    /// CatalogState received after the publish.
    bool catalog_state_dirty = false;

    bool room_state_seen = false;

    stage current_stage = stage::Idle;

    loading_phase loading_step = loading_phase::StartServer;

    /// One request at a time, so a later verification never overtakes an
    /// earlier one.
    bool upload_loading = false;

    bool chat_pending = false;

    /// The outcome of the last add the room answered; the window shows the
    /// acceptance or the localized refusal once and then clears the pair.
    bool bot_result_seen = false;

    bot_add_reason bot_result = bot_add_reason::None;

    std::array<std::uint8_t, hash_size> thumbnail_hash{};

    std::array<std::uint8_t, hash_size> upload_hash{};
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_CONTEXT_H
