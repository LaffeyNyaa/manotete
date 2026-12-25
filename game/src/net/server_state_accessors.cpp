#include "manotete/game/net/server_state_accessors.h"

#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_catalog.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_peers.h"
#include "manotete/game/net/server_roles.h"
#include "manotete/game/net/server_scripts.h"
#include "manotete/game/net/server_voice.h"

namespace manotete::game::net {
struct server_state_accessors::impl {
    server_catalog catalog_comp;
    server_peers peers_comp;
    server_roles roles_comp;
    server_voice voice_comp;
    server_scripts scripts_comp;
    server_bots bots_comp;
    server_packet_io packet_io_comp;

    session *owner = nullptr;

    /// The global playlist ordinal the room is currently playing, with the
    /// tick it started at; the host owns it because only the host's tracks
    /// reach their end.
    std::uint32_t music_index = no_music_index;

    /// Counts the CatalogState reports the room processed; a script publish
    /// ticket is the value at the moment its files were registered.
    std::uint32_t catalog_state_seq = 0;

    std::uint64_t music_started_ticks = 0;
    std::uint64_t music_length_ms = 0;
    std::uint64_t music_probe_token = 0;

    /// The length probe in flight and the ticks of the last playlist retry;
    /// both belong to the room, so a second room in the same process starts
    /// without inheriting the first one's pending answer.
    music_length_probe music_probe;

    std::uint64_t music_retry_ticks = 0;

    /// The last time the room logged its memory figures.
    std::uint64_t memory_log_ticks = 0;

    /// Room-snapshot broadcast scheduling: every update frame numbers itself,
    /// and a broadcast that finds the frame already flushed defers a merged
    /// snapshot to the next interval instead of shipping another full state.
    /// The first event of a frame still ships on the spot.
    std::uint64_t room_frame = 0;

    std::uint64_t room_flushed_frame = 0;
    std::uint64_t room_broadcast_ticks = 0;
    std::array<std::uint8_t, hash_size> thumbnail_hash{};

    /// This room plays with its own role list instead of each player's.
    bool host_characters = false;

    /// The room admits players: the host reached the role cards, or a served
    /// room finished preparing. Before that only the local client may connect
    /// so the host can fill the room before the first guest appears.
    bool room_open = false;

    bool music_clock_running = false;
    bool room_dirty = false;
    bool has_thumbnail = false;

    server_item_state item_state_data;
};

server_state_accessors::server_state_accessors()
    : impl_(std::make_unique<impl>()) {}

server_state_accessors::~server_state_accessors() {
    impl_->scripts_comp.script_list_sent() = {};
    impl_->scripts_comp.script_list_valid() = false;
    impl_->scripts_comp.scripts().clear();
    impl_->scripts_comp.script_stores().clear();

    if (!impl_->scripts_comp.script_room_dir().empty()) {
        engine::platform::file::file_io::remove_tree_quiet(
            impl_->scripts_comp.script_room_dir());

        impl_->scripts_comp.script_room_dir().clear();
    }
}

server_catalog &server_state_accessors::catalog_component() {
    return impl_->catalog_comp;
}

const server_catalog &server_state_accessors::catalog_component() const {
    return impl_->catalog_comp;
}

server_peers &server_state_accessors::peers_component() {
    return impl_->peers_comp;
}

const server_peers &server_state_accessors::peers_component() const {
    return impl_->peers_comp;
}

server_roles &server_state_accessors::roles_component() {
    return impl_->roles_comp;
}

const server_roles &server_state_accessors::roles_component() const {
    return impl_->roles_comp;
}

server_voice &server_state_accessors::voice_component() {
    return impl_->voice_comp;
}

const server_voice &server_state_accessors::voice_component() const {
    return impl_->voice_comp;
}

server_scripts &server_state_accessors::scripts_component() {
    return impl_->scripts_comp;
}

const server_scripts &server_state_accessors::scripts_component() const {
    return impl_->scripts_comp;
}

server_bots &server_state_accessors::bots_component() {
    return impl_->bots_comp;
}

const server_bots &server_state_accessors::bots_component() const {
    return impl_->bots_comp;
}

server_packet_io &server_state_accessors::packet_io_component() {
    return impl_->packet_io_comp;
}

const server_packet_io &server_state_accessors::packet_io_component() const {
    return impl_->packet_io_comp;
}

session *&server_state_accessors::owner() { return impl_->owner; }

session *const &server_state_accessors::owner() const { return impl_->owner; }

std::vector<server_catalog_entry> &server_state_accessors::catalog() {
    return impl_->catalog_comp.catalog();
}

const std::vector<server_catalog_entry> &
server_state_accessors::catalog() const {
    return impl_->catalog_comp.catalog();
}

std::vector<server_resource> &server_state_accessors::resources() {
    return impl_->catalog_comp.resources();
}

const std::vector<server_resource> &server_state_accessors::resources() const {
    return impl_->catalog_comp.resources();
}

std::vector<server_peer> &server_state_accessors::peers() {
    return impl_->peers_comp.peers();
}

const std::vector<server_peer> &server_state_accessors::peers() const {
    return impl_->peers_comp.peers();
}

std::vector<server_bot> &server_state_accessors::bots() {
    return impl_->bots_comp.bots();
}

const std::vector<server_bot> &server_state_accessors::bots() const {
    return impl_->bots_comp.bots();
}

std::uint32_t &server_state_accessors::next_bot_id() {
    return impl_->bots_comp.next_bot_id();
}

const std::uint32_t &server_state_accessors::next_bot_id() const {
    return impl_->bots_comp.next_bot_id();
}

std::uint32_t &server_state_accessors::next_preset_utterance() {
    return impl_->voice_comp.next_preset_utterance();
}

const std::uint32_t &server_state_accessors::next_preset_utterance() const {
    return impl_->voice_comp.next_preset_utterance();
}

std::vector<server_voice_stream> &server_state_accessors::voice_streams() {
    return impl_->voice_comp.voice_streams();
}

const std::vector<server_voice_stream> &
server_state_accessors::voice_streams() const {
    return impl_->voice_comp.voice_streams();
}

std::vector<std::uint8_t> &server_state_accessors::voice_buffer() {
    return impl_->voice_comp.voice_buffer();
}

const std::vector<std::uint8_t> &server_state_accessors::voice_buffer() const {
    return impl_->voice_comp.voice_buffer();
}

std::vector<std::uint8_t> &server_state_accessors::download_buffer() {
    return impl_->packet_io_comp.download_buffer();
}

const std::vector<std::uint8_t> &
server_state_accessors::download_buffer() const {
    return impl_->packet_io_comp.download_buffer();
}

std::vector<std::uint8_t> &server_state_accessors::room_packet() {
    return impl_->packet_io_comp.room_packet();
}

const std::vector<std::uint8_t> &server_state_accessors::room_packet() const {
    return impl_->packet_io_comp.room_packet();
}

std::vector<std::uint8_t> &server_state_accessors::catalog_packet() {
    return impl_->packet_io_comp.catalog_packet();
}

const std::vector<std::uint8_t> &
server_state_accessors::catalog_packet() const {
    return impl_->packet_io_comp.catalog_packet();
}

std::array<message_catalog_entry, catalog_batch_limit> &
server_state_accessors::catalog_batch() {
    return impl_->packet_io_comp.catalog_batch();
}

const std::array<message_catalog_entry, catalog_batch_limit> &
server_state_accessors::catalog_batch() const {
    return impl_->packet_io_comp.catalog_batch();
}

std::vector<std::uint8_t> &server_state_accessors::history_buffer() {
    return impl_->packet_io_comp.history_buffer();
}

const std::vector<std::uint8_t> &
server_state_accessors::history_buffer() const {
    return impl_->packet_io_comp.history_buffer();
}

std::vector<message_player> &server_state_accessors::standing_buffer() {
    return impl_->packet_io_comp.standing_buffer();
}

const std::vector<message_player> &
server_state_accessors::standing_buffer() const {
    return impl_->packet_io_comp.standing_buffer();
}

std::unordered_map<std::string,
                   std::unique_ptr<engine::platform::file::stream>> &
server_state_accessors::stream_handles() {
    return impl_->catalog_comp.stream_handles();
}

const std::unordered_map<std::string,
                         std::unique_ptr<engine::platform::file::stream>> &
server_state_accessors::stream_handles() const {
    return impl_->catalog_comp.stream_handles();
}

std::size_t &server_state_accessors::upload_bytes() {
    return impl_->catalog_comp.upload_bytes();
}

const std::size_t &server_state_accessors::upload_bytes() const {
    return impl_->catalog_comp.upload_bytes();
}

std::string &server_state_accessors::bots_provider() {
    return impl_->bots_comp.bots_provider();
}

const std::string &server_state_accessors::bots_provider() const {
    return impl_->bots_comp.bots_provider();
}

std::string &server_state_accessors::bots_model() {
    return impl_->bots_comp.bots_model();
}

const std::string &server_state_accessors::bots_model() const {
    return impl_->bots_comp.bots_model();
}

std::string &server_state_accessors::bots_key() {
    return impl_->bots_comp.bots_key();
}

const std::string &server_state_accessors::bots_key() const {
    return impl_->bots_comp.bots_key();
}

std::unique_ptr<engine::core::task_pool> &server_state_accessors::bot_tasks() {
    return impl_->bots_comp.bot_tasks();
}

const std::unique_ptr<engine::core::task_pool> &
server_state_accessors::bot_tasks() const {
    return impl_->bots_comp.bot_tasks();
}

std::array<std::uint64_t, max_scenes> &
server_state_accessors::cooldown_until() {
    return impl_->roles_comp.cooldown_until();
}

const std::array<std::uint64_t, max_scenes> &
server_state_accessors::cooldown_until() const {
    return impl_->roles_comp.cooldown_until();
}

std::vector<server_role> &server_state_accessors::roles() {
    return impl_->roles_comp.roles();
}

const std::vector<server_role> &server_state_accessors::roles() const {
    return impl_->roles_comp.roles();
}

std::uint32_t &server_state_accessors::music_index() {
    return impl_->music_index;
}

const std::uint32_t &server_state_accessors::music_index() const {
    return impl_->music_index;
}

std::uint32_t &server_state_accessors::catalog_state_seq() {
    return impl_->catalog_state_seq;
}

const std::uint32_t &server_state_accessors::catalog_state_seq() const {
    return impl_->catalog_state_seq;
}

std::uint64_t &server_state_accessors::music_started_ticks() {
    return impl_->music_started_ticks;
}

const std::uint64_t &server_state_accessors::music_started_ticks() const {
    return impl_->music_started_ticks;
}

std::uint64_t &server_state_accessors::music_length_ms() {
    return impl_->music_length_ms;
}

const std::uint64_t &server_state_accessors::music_length_ms() const {
    return impl_->music_length_ms;
}

std::uint64_t &server_state_accessors::music_probe_token() {
    return impl_->music_probe_token;
}

const std::uint64_t &server_state_accessors::music_probe_token() const {
    return impl_->music_probe_token;
}

music_length_probe &server_state_accessors::music_probe() {
    return impl_->music_probe;
}

const music_length_probe &server_state_accessors::music_probe() const {
    return impl_->music_probe;
}

std::uint64_t &server_state_accessors::music_retry_ticks() {
    return impl_->music_retry_ticks;
}

const std::uint64_t &server_state_accessors::music_retry_ticks() const {
    return impl_->music_retry_ticks;
}

std::uint64_t &server_state_accessors::need_warn_ticks() {
    return impl_->catalog_comp.need_warn_ticks();
}

const std::uint64_t &server_state_accessors::need_warn_ticks() const {
    return impl_->catalog_comp.need_warn_ticks();
}

std::uint64_t &server_state_accessors::read_warn_ticks() {
    return impl_->catalog_comp.read_warn_ticks();
}

const std::uint64_t &server_state_accessors::read_warn_ticks() const {
    return impl_->catalog_comp.read_warn_ticks();
}

std::uint64_t &server_state_accessors::accept_log_ticks() {
    return impl_->peers_comp.accept_log_ticks();
}

const std::uint64_t &server_state_accessors::accept_log_ticks() const {
    return impl_->peers_comp.accept_log_ticks();
}

std::uint64_t &server_state_accessors::reclaim_ticks() {
    return impl_->catalog_comp.reclaim_ticks();
}

const std::uint64_t &server_state_accessors::reclaim_ticks() const {
    return impl_->catalog_comp.reclaim_ticks();
}

std::uint64_t &server_state_accessors::memory_log_ticks() {
    return impl_->memory_log_ticks;
}

const std::uint64_t &server_state_accessors::memory_log_ticks() const {
    return impl_->memory_log_ticks;
}

std::uint64_t &server_state_accessors::ping_ticks() {
    return impl_->peers_comp.ping_ticks();
}

const std::uint64_t &server_state_accessors::ping_ticks() const {
    return impl_->peers_comp.ping_ticks();
}

std::uint64_t &server_state_accessors::room_frame() {
    return impl_->room_frame;
}

const std::uint64_t &server_state_accessors::room_frame() const {
    return impl_->room_frame;
}

std::uint64_t &server_state_accessors::room_flushed_frame() {
    return impl_->room_flushed_frame;
}

const std::uint64_t &server_state_accessors::room_flushed_frame() const {
    return impl_->room_flushed_frame;
}

std::uint64_t &server_state_accessors::room_broadcast_ticks() {
    return impl_->room_broadcast_ticks;
}

const std::uint64_t &server_state_accessors::room_broadcast_ticks() const {
    return impl_->room_broadcast_ticks;
}

std::unordered_map<std::string, std::size_t> &
server_state_accessors::catalog_rows() {
    return impl_->catalog_comp.catalog_rows();
}

std::unordered_map<std::string, std::size_t> &
server_state_accessors::catalog_rows() const {
    return impl_->catalog_comp.catalog_rows();
}

std::unordered_map<std::string, std::size_t> &
server_state_accessors::resource_rows() {
    return impl_->catalog_comp.resource_rows();
}

std::unordered_map<std::string, std::size_t> &
server_state_accessors::resource_rows() const {
    return impl_->catalog_comp.resource_rows();
}

std::array<std::uint8_t, hash_size> &server_state_accessors::thumbnail_hash() {
    return impl_->thumbnail_hash;
}

const std::array<std::uint8_t, hash_size> &
server_state_accessors::thumbnail_hash() const {
    return impl_->thumbnail_hash;
}

std::mutex &server_state_accessors::reads_mutex() {
    return impl_->catalog_comp.reads_mutex();
}

const std::mutex &server_state_accessors::reads_mutex() const {
    return impl_->catalog_comp.reads_mutex();
}

std::vector<std::shared_ptr<resource_read>> &
server_state_accessors::reads_done() {
    return impl_->catalog_comp.reads_done();
}

const std::vector<std::shared_ptr<resource_read>> &
server_state_accessors::reads_done() const {
    return impl_->catalog_comp.reads_done();
}

std::vector<std::shared_ptr<resource_read>> &
server_state_accessors::reads_running() {
    return impl_->catalog_comp.reads_running();
}

const std::vector<std::shared_ptr<resource_read>> &
server_state_accessors::reads_running() const {
    return impl_->catalog_comp.reads_running();
}

std::mutex &server_state_accessors::bot_publish_mutex() {
    return impl_->bots_comp.bot_publish_mutex();
}

const std::mutex &server_state_accessors::bot_publish_mutex() const {
    return impl_->bots_comp.bot_publish_mutex();
}

std::deque<bot_publish_batch> &server_state_accessors::bot_publish_done() {
    return impl_->bots_comp.bot_publish_done();
}

const std::deque<bot_publish_batch> &
server_state_accessors::bot_publish_done() const {
    return impl_->bots_comp.bot_publish_done();
}

std::mutex &server_state_accessors::preset_mutex() {
    return impl_->voice_comp.preset_mutex();
}

const std::mutex &server_state_accessors::preset_mutex() const {
    return impl_->voice_comp.preset_mutex();
}

std::vector<std::shared_ptr<preset_voice>> &
server_state_accessors::preset_pending() {
    return impl_->voice_comp.preset_pending();
}

const std::vector<std::shared_ptr<preset_voice>> &
server_state_accessors::preset_pending() const {
    return impl_->voice_comp.preset_pending();
}

std::deque<std::shared_ptr<preset_voice>> &
server_state_accessors::preset_done() {
    return impl_->voice_comp.preset_done();
}

const std::deque<std::shared_ptr<preset_voice>> &
server_state_accessors::preset_done() const {
    return impl_->voice_comp.preset_done();
}

std::vector<std::shared_ptr<preset_voice>> &
server_state_accessors::preset_streams() {
    return impl_->voice_comp.preset_streams();
}

const std::vector<std::shared_ptr<preset_voice>> &
server_state_accessors::preset_streams() const {
    return impl_->voice_comp.preset_streams();
}

std::vector<server_script> &server_state_accessors::scripts() {
    return impl_->scripts_comp.scripts();
}

const std::vector<server_script> &server_state_accessors::scripts() const {
    return impl_->scripts_comp.scripts();
}

struct server_script_playback &server_state_accessors::script_playback() {
    return impl_->scripts_comp.script_playback();
}

const struct server_script_playback &
server_state_accessors::script_playback() const {
    return impl_->scripts_comp.script_playback();
}

std::uint32_t &server_state_accessors::next_script_utterance() {
    return impl_->scripts_comp.next_script_utterance();
}

const std::uint32_t &server_state_accessors::next_script_utterance() const {
    return impl_->scripts_comp.next_script_utterance();
}

std::uint32_t &server_state_accessors::script_generation() {
    return impl_->scripts_comp.script_generation();
}

const std::uint32_t &server_state_accessors::script_generation() const {
    return impl_->scripts_comp.script_generation();
}

std::mutex &server_state_accessors::script_publish_mutex() {
    return impl_->scripts_comp.script_publish_mutex();
}

const std::mutex &server_state_accessors::script_publish_mutex() const {
    return impl_->scripts_comp.script_publish_mutex();
}

std::deque<script_publish_batch> &
server_state_accessors::script_publish_done() {
    return impl_->scripts_comp.script_publish_done();
}

const std::deque<script_publish_batch> &
server_state_accessors::script_publish_done() const {
    return impl_->scripts_comp.script_publish_done();
}

std::mutex &server_state_accessors::local_publish_mutex() {
    return impl_->catalog_comp.local_publish_mutex();
}

const std::mutex &server_state_accessors::local_publish_mutex() const {
    return impl_->catalog_comp.local_publish_mutex();
}

std::deque<local_publish_result> &server_state_accessors::local_publish_done() {
    return impl_->catalog_comp.local_publish_done();
}

const std::deque<local_publish_result> &
server_state_accessors::local_publish_done() const {
    return impl_->catalog_comp.local_publish_done();
}

std::string &server_state_accessors::script_room_dir() {
    return impl_->scripts_comp.script_room_dir();
}

const std::string &server_state_accessors::script_room_dir() const {
    return impl_->scripts_comp.script_room_dir();
}

std::vector<std::shared_ptr<data::store>> &
server_state_accessors::script_stores() {
    return impl_->scripts_comp.script_stores();
}

const std::vector<std::shared_ptr<data::store>> &
server_state_accessors::script_stores() const {
    return impl_->scripts_comp.script_stores();
}

std::mutex &server_state_accessors::script_snapshot_mutex() {
    return impl_->scripts_comp.script_snapshot_mutex();
}

const std::mutex &server_state_accessors::script_snapshot_mutex() const {
    return impl_->scripts_comp.script_snapshot_mutex();
}

std::deque<script_snapshot_result> &
server_state_accessors::script_snapshot_done() {
    return impl_->scripts_comp.script_snapshot_done();
}

const std::deque<script_snapshot_result> &
server_state_accessors::script_snapshot_done() const {
    return impl_->scripts_comp.script_snapshot_done();
}

message_script_list &server_state_accessors::script_list_sent() {
    return impl_->scripts_comp.script_list_sent();
}

const message_script_list &server_state_accessors::script_list_sent() const {
    return impl_->scripts_comp.script_list_sent();
}

bool &server_state_accessors::host_characters() {
    return impl_->host_characters;
}

const bool &server_state_accessors::host_characters() const {
    return impl_->host_characters;
}

bool &server_state_accessors::room_open() { return impl_->room_open; }

const bool &server_state_accessors::room_open() const {
    return impl_->room_open;
}

bool &server_state_accessors::music_clock_running() {
    return impl_->music_clock_running;
}

const bool &server_state_accessors::music_clock_running() const {
    return impl_->music_clock_running;
}

bool &server_state_accessors::room_dirty() { return impl_->room_dirty; }

const bool &server_state_accessors::room_dirty() const {
    return impl_->room_dirty;
}

bool &server_state_accessors::has_thumbnail() { return impl_->has_thumbnail; }

const bool &server_state_accessors::has_thumbnail() const {
    return impl_->has_thumbnail;
}

bool &server_state_accessors::script_list_valid() {
    return impl_->scripts_comp.script_list_valid();
}

const bool &server_state_accessors::script_list_valid() const {
    return impl_->scripts_comp.script_list_valid();
}

server_item_state &server_state_accessors::item_state() {
    return impl_->item_state_data;
}

const server_item_state &server_state_accessors::item_state() const {
    return impl_->item_state_data;
}
} // namespace manotete::game::net
