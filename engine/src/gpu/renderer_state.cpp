#include "manotete/engine/gpu/renderer_state.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <ranges>
#include <utility>
#include <vector>

namespace manotete::engine::gpu {
struct renderer_state::impl {
    int max_texture_size = 0;
    std::vector<texture_slot> textures;
    texture_id next_texture_id = 1;
    bool shader_cache_pending = false;
    std::uint32_t warmup_step = 0;

    [[nodiscard]] texture_slot *find(texture_id id) {
        const auto found = std::ranges::find(textures, id, &texture_slot::id);
        return found == textures.end() ? nullptr : &*found;
    }
};

renderer_state::renderer_state() : impl_(std::make_unique<impl>()) {}

renderer_state::~renderer_state() = default;

void renderer_state::apply_capabilities(
    const backend_capabilities &capabilities) {
    impl_->max_texture_size = capabilities.max_texture_size;
    impl_->shader_cache_pending = capabilities.shader_cache_pending;
    impl_->warmup_step = 0;
    impl_->next_texture_id = 1;
    impl_->textures.clear();
}

const texture_slot *renderer_state::find_texture(texture_id id) const {
    if (id == texture_none) {
        return nullptr;
    }

    const auto found =
        std::ranges::find(impl_->textures, id, &texture_slot::id);

    return found == impl_->textures.end() ? nullptr : &*found;
}

texture_slot *renderer_state::find_texture(texture_id id) {
    if (id == texture_none) {
        return nullptr;
    }

    return impl_->find(id);
}

texture_slot *renderer_state::reserve_texture_slot() {
    impl_->textures.emplace_back();
    return &impl_->textures.back();
}

texture_id renderer_state::add_texture(const texture_slot &slot) {
    texture_slot *reserved = reserve_texture_slot();
    *reserved = slot;
    const texture_id id = impl_->next_texture_id++;
    reserved->id = id;
    return id;
}

std::uintptr_t renderer_state::remove_texture(texture_id id) {
    texture_slot *slot = find_texture(id);

    if (slot == nullptr) {
        return 0;
    }

    const std::uintptr_t handle = slot->handle;
    *slot = impl_->textures.back();
    impl_->textures.pop_back();
    return handle;
}

std::pair<int, int> renderer_state::texture_size(texture_id id) const {
    const texture_slot *slot = find_texture(id);

    if (slot == nullptr) {
        return {0, 0};
    }

    return {slot->width, slot->height};
}

std::vector<std::uintptr_t> renderer_state::texture_handles() const {
    std::vector<std::uintptr_t> handles;
    handles.reserve(impl_->textures.size());

    for (const texture_slot &slot : impl_->textures) {
        handles.push_back(slot.handle);
    }

    return handles;
}

int renderer_state::max_texture_size() const { return impl_->max_texture_size; }

bool renderer_state::advance_warmup(std::uint32_t total) {
    if (impl_->warmup_step >= total) {
        impl_->shader_cache_pending = false;
        return false;
    }

    ++impl_->warmup_step;
    return true;
}

std::uint32_t renderer_state::warmup_step() const { return impl_->warmup_step; }

bool renderer_state::shader_cache_pending() const {
    return impl_->shader_cache_pending;
}
} // namespace manotete::engine::gpu
