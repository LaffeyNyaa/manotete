#ifndef MANOTETE_GAME_ASSETS_CACHE_H
#define MANOTETE_GAME_ASSETS_CACHE_H

#include <memory>
#include <string>
#include <string_view>

#include "manotete/engine/gpu/renderer.h"

namespace manotete::game::assets {
/** Decodes image files on worker threads and caches the uploaded textures. */
class cache {
  public:
    explicit cache(engine::gpu::renderer &gpu);
    ~cache();
    cache(const cache &) = delete;
    cache &operator=(const cache &) = delete;
    cache(cache &&) = delete;
    cache &operator=(cache &&) = delete;

    /** Unknown paths decode on a worker thread and upload on the main thread,
        so this returns no texture until that finishes. A new path is copied, so
        the view never has to outlive the call. */
    engine::gpu::texture_id texture(std::string_view path);

    /** Starts loading a path without waiting for the texture. */
    void prefetch(std::string_view path);

    /** Uploads finished decodes within a per-frame budget. Call once per frame.
     */
    void pump();

    /** Textures that are still being decoded or uploaded. */
    [[nodiscard]] std::uint32_t pending() const;

    [[nodiscard]] bool loaded(std::string_view path) const;

    /** True once the asset is uploaded or has permanently failed; false while
        it is queued, decoding or waiting for a retry. */
    [[nodiscard]] bool settled(std::string_view path) const;

    /** Marks the asset at a path for reloading; the texture in view stays until
        the new one is ready. */
    void invalidate(std::string_view path);

    void drop(std::string_view path);

    void clear();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::assets

#endif // MANOTETE_GAME_ASSETS_CACHE_H
