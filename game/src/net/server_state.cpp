#include "manotete/game/net/server_state.h"

#include <memory>
#include <string>

#include "manotete/game/data/model.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_catalog.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_peers.h"
#include "manotete/game/net/server_roles.h"
#include "manotete/game/net/server_scripts.h"
#include "manotete/game/net/server_voice.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
struct server_roles::impl {
    std::array<std::uint64_t, max_scenes> cooldown_until{};
    std::vector<server_role> roles;
};

server_roles::server_roles() : impl_(std::make_unique<impl>()) {}

server_roles::~server_roles() = default;

std::array<std::uint64_t, max_scenes> &server_roles::cooldown_until() {
    return impl_->cooldown_until;
}

const std::array<std::uint64_t, max_scenes> &
server_roles::cooldown_until() const {
    return impl_->cooldown_until;
}

std::vector<server_role> &server_roles::roles() { return impl_->roles; }

const std::vector<server_role> &server_roles::roles() const {
    return impl_->roles;
}

struct server_voice::impl {
    /// The next id a preset utterance takes; preset voices own the top half of
    /// the utterance range so the synthesizer never reuses one.
    std::uint32_t next_preset_utterance = preset_utterance_base;

    /// The broadcast voices the bots are still waiting on, so a bot speaks only
    /// after the previous utterance's audio really drained instead of after a
    /// text estimate of its length.
    std::vector<server_voice_stream> voice_streams;

    /// The send buffer every broadcast voice chunk is built in: the network
    /// layer copies a packet before `send` returns, so one vector serves every
    /// chunk of a frame and only grows when a chunk needs more than it holds.
    std::vector<std::uint8_t> voice_buffer;

    /// Guards `preset_pending` and `preset_done`; the decode workers push, the
    /// main thread drains.
    std::mutex preset_mutex;

    /// Preset voices decoding on a worker; a speaker keeps at most one.
    std::vector<std::shared_ptr<preset_voice>> preset_pending;

    std::deque<std::shared_ptr<preset_voice>> preset_done;

    /// Preset voices decoded and streaming their chunks in real time.
    std::vector<std::shared_ptr<preset_voice>> preset_streams;
};

server_voice::server_voice() : impl_(std::make_unique<impl>()) {}

server_voice::~server_voice() = default;

std::uint32_t &server_voice::next_preset_utterance() {
    return impl_->next_preset_utterance;
}

const std::uint32_t &server_voice::next_preset_utterance() const {
    return impl_->next_preset_utterance;
}

std::vector<server_voice_stream> &server_voice::voice_streams() {
    return impl_->voice_streams;
}

const std::vector<server_voice_stream> &server_voice::voice_streams() const {
    return impl_->voice_streams;
}

std::vector<std::uint8_t> &server_voice::voice_buffer() {
    return impl_->voice_buffer;
}

const std::vector<std::uint8_t> &server_voice::voice_buffer() const {
    return impl_->voice_buffer;
}

std::mutex &server_voice::preset_mutex() { return impl_->preset_mutex; }

const std::mutex &server_voice::preset_mutex() const {
    return impl_->preset_mutex;
}

std::vector<std::shared_ptr<preset_voice>> &server_voice::preset_pending() {
    return impl_->preset_pending;
}

const std::vector<std::shared_ptr<preset_voice>> &
server_voice::preset_pending() const {
    return impl_->preset_pending;
}

std::deque<std::shared_ptr<preset_voice>> &server_voice::preset_done() {
    return impl_->preset_done;
}

const std::deque<std::shared_ptr<preset_voice>> &
server_voice::preset_done() const {
    return impl_->preset_done;
}

std::vector<std::shared_ptr<preset_voice>> &server_voice::preset_streams() {
    return impl_->preset_streams;
}

const std::vector<std::shared_ptr<preset_voice>> &
server_voice::preset_streams() const {
    return impl_->preset_streams;
}

server_state::server_state(session &session_data, const boot_digests &digests) {
    owner() = &session_data;

    const session_context &ctx = session_data.context();

    bots_provider() = ctx.bots_provider;
    bots_model() = ctx.bots_model;
    bots_key() = ctx.bots_key;

    if (ctx.bots_allowed) {
        bot_tasks() = std::make_unique<engine::core::task_pool>(2);
    }

    const data::map *map_data = server_map();

    if (map_data != nullptr && !map_data->thumbnail.empty()) {
        const std::string path = ctx.game->data()->path(map_data->thumbnail);

        if (const engine::core::sha256_digest *digest = digests.find(path)) {
            thumbnail_hash() = *digest;
            has_thumbnail() = true;
        }
    }

    roles_build(digests);
}

server_state::~server_state() = default;
} // namespace manotete::game::net
