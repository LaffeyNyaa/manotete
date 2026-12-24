#include "manotete/game/net/server_scripts.h"

namespace manotete::game::net {
struct server_scripts::impl {
    /// The scripts this room holds and the one playback it can run; host
    /// library scripts read from the host's library, while uploaded snapshots
    /// resolve their files from their own extracted store.
    std::vector<server_script> scripts;

    struct server_script_playback script_playback;

    /// The next id a script voice takes; scripts own their own range so a voice
    /// never mixes with a preset or a synthesized utterance.
    std::uint32_t next_script_utterance = script_utterance_base;

    /// Counts the script adds the room has seen, so a publish batch can tell
    /// whether its entry is still the one it was hashed for.
    std::uint32_t script_generation = 0;

    /// Script assets hashing on a worker; the main thread registers them in
    /// batch order, which keeps a script's catalog entries ordered.
    std::mutex script_publish_mutex;

    std::deque<script_publish_batch> script_publish_done;

    /// The per-room root uploaded snapshots extract under, removed with the
    /// room; empty until the first snapshot is prepared.
    std::string script_room_dir;

    /// Extracted snapshot libraries kept alive after their entries are
    /// removed, because a playback or a download may still read them.
    std::vector<std::shared_ptr<data::store>> script_stores;

    /// Snapshot archives extracting and hashing on a worker; the main thread
    /// registers their catalog files in completion order.
    std::mutex script_snapshot_mutex;

    std::deque<script_snapshot_result> script_snapshot_done;

    /// The last ScriptList broadcast, so the frame loop only sends a new list
    /// when some row's uploaded, published or synced state changed.
    message_script_list script_list_sent{};

    bool script_list_valid = false;
};

server_scripts::server_scripts() : impl_(std::make_unique<impl>()) {}

server_scripts::~server_scripts() = default;

std::vector<server_script> &server_scripts::scripts() { return impl_->scripts; }

const std::vector<server_script> &server_scripts::scripts() const {
    return impl_->scripts;
}

struct server_script_playback &server_scripts::script_playback() {
    return impl_->script_playback;
}

const struct server_script_playback &server_scripts::script_playback() const {
    return impl_->script_playback;
}

std::uint32_t &server_scripts::next_script_utterance() {
    return impl_->next_script_utterance;
}

const std::uint32_t &server_scripts::next_script_utterance() const {
    return impl_->next_script_utterance;
}

std::uint32_t &server_scripts::script_generation() {
    return impl_->script_generation;
}

const std::uint32_t &server_scripts::script_generation() const {
    return impl_->script_generation;
}

std::mutex &server_scripts::script_publish_mutex() {
    return impl_->script_publish_mutex;
}

const std::mutex &server_scripts::script_publish_mutex() const {
    return impl_->script_publish_mutex;
}

std::deque<script_publish_batch> &server_scripts::script_publish_done() {
    return impl_->script_publish_done;
}

const std::deque<script_publish_batch> &
server_scripts::script_publish_done() const {
    return impl_->script_publish_done;
}

std::string &server_scripts::script_room_dir() {
    return impl_->script_room_dir;
}

const std::string &server_scripts::script_room_dir() const {
    return impl_->script_room_dir;
}

std::vector<std::shared_ptr<data::store>> &server_scripts::script_stores() {
    return impl_->script_stores;
}

const std::vector<std::shared_ptr<data::store>> &
server_scripts::script_stores() const {
    return impl_->script_stores;
}

std::mutex &server_scripts::script_snapshot_mutex() {
    return impl_->script_snapshot_mutex;
}

const std::mutex &server_scripts::script_snapshot_mutex() const {
    return impl_->script_snapshot_mutex;
}

std::deque<script_snapshot_result> &server_scripts::script_snapshot_done() {
    return impl_->script_snapshot_done;
}

const std::deque<script_snapshot_result> &
server_scripts::script_snapshot_done() const {
    return impl_->script_snapshot_done;
}

message_script_list &server_scripts::script_list_sent() {
    return impl_->script_list_sent;
}

const message_script_list &server_scripts::script_list_sent() const {
    return impl_->script_list_sent;
}

bool &server_scripts::script_list_valid() { return impl_->script_list_valid; }

const bool &server_scripts::script_list_valid() const {
    return impl_->script_list_valid;
}
} // namespace manotete::game::net
