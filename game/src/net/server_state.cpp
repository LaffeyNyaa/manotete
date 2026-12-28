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
    std::uint32_t next_preset_utterance = preset_utterance_base;

    std::vector<server_voice_stream> voice_streams;

    std::vector<std::uint8_t> voice_buffer;

    std::mutex preset_mutex;

    std::vector<std::shared_ptr<preset_voice>> preset_pending;

    std::deque<std::shared_ptr<preset_voice>> preset_done;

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
