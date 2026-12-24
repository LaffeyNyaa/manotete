#ifndef MANOTETE_ENGINE_GPU_RENDERER_STATE_H
#define MANOTETE_ENGINE_GPU_RENDERER_STATE_H

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/backend_capabilities.h"
#include "manotete/engine/gpu/renderer.h"

namespace manotete::engine::gpu {
/// One live texture's renderer-side identity and its backend view handle.
struct texture_slot {
    texture_id id = texture_none;
    std::uintptr_t handle = 0;
    int width = 0;
    int height = 0;
    texture_format format = texture_format::Rgba8;
};

/// Texture table and warm-up progress owned by the renderer alone, so the
/// platform backend never needs a reference to renderer state.
class renderer_state {
  public:
    renderer_state();
    ~renderer_state();
    renderer_state(const renderer_state &) = delete;
    renderer_state &operator=(const renderer_state &) = delete;
    renderer_state(renderer_state &&) = delete;
    renderer_state &operator=(renderer_state &&) = delete;

    /// Installs the limits and cache status reported by a newly created
    /// backend, resetting warm-up progress.
    /// @param capabilities Limits and cache status returned by backend::create.
    void apply_capabilities(const backend_capabilities &capabilities);

    [[nodiscard]] const texture_slot *find_texture(texture_id id) const;
    [[nodiscard]] texture_slot *find_texture(texture_id id);

    /// Appends an unassigned slot; the caller commits its fields and id.
    /// @return Pointer to the new slot.
    /// @throws std::bad_alloc when the table cannot grow.
    [[nodiscard]] texture_slot *reserve_texture_slot();

    /// Registers `slot` under a fresh id; its `id` field is ignored.
    /// @param slot Texture geometry and backend handle to register.
    /// @return The id assigned to the slot.
    /// @throws std::bad_alloc when the table cannot grow.
    texture_id add_texture(const texture_slot &slot);

    /// Removes `id` and returns its backend handle, or 0 for an unknown id.
    /// @param id Renderer-side texture id.
    /// @return The backend handle the caller must destroy.
    std::uintptr_t remove_texture(texture_id id);

    /// @param id Renderer-side texture id.
    /// @return The texture's width and height, or {0, 0} for unknown ids.
    [[nodiscard]] std::pair<int, int> texture_size(texture_id id) const;

    [[nodiscard]] std::vector<std::uintptr_t> texture_handles() const;

    [[nodiscard]] int max_texture_size() const;

    /// Runs one warm-up step while `warmup_step` is below `total`, otherwise
    /// clears the pending flag so the caller can store the cache.
    /// @param total Steps the backend needs before the cache is complete.
    /// @return True when a warm-up step was executed.
    bool advance_warmup(std::uint32_t total);

    [[nodiscard]] std::uint32_t warmup_step() const;
    [[nodiscard]] bool shader_cache_pending() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_RENDERER_STATE_H
