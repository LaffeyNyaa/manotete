#ifndef MANOTETE_ENGINE_UI_TEXT_ATLAS_H
#define MANOTETE_ENGINE_UI_TEXT_ATLAS_H

#include <cstdint>
#include <memory>
#include <span>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/text_atlas_types.h"

namespace manotete::engine::ui {
/// Packs glyph distance fields into square pages of one single-channel texture,
/// so a single glyph serves every dp size the interface draws.
class text_atlas {
  public:
    /// Side length in texels of every page.
    static constexpr int page_size = 2048;

    /// @throws std::runtime_error when the first page cannot be created.
    /// @throws std::bad_alloc when a container or string grows.
    explicit text_atlas(gpu::renderer &gpu);

    ~text_atlas();
    text_atlas(text_atlas &&atlas) noexcept;
    text_atlas &operator=(text_atlas &&atlas) noexcept;
    text_atlas(const text_atlas &) = delete;
    text_atlas &operator=(const text_atlas &) = delete;

    /// @param extent Glyph extent to test.
    /// @return False for an extent that can never fit on a page; never retry
    /// one.
    static bool holds(const texel_extent &extent);

    /// Reserves room for a glyph of this extent, opening a new page when the
    /// current ones are full; false when the atlas is full.
    /// @throws std::bad_alloc when a container or string grows.
    bool reserve(const texel_extent &extent, atlas_slot &slot);

    void upload(const atlas_slot &slot, const texel_extent &extent,
                std::span<const std::uint8_t> texels);

    [[nodiscard]] gpu::texture_id texture(int page) const;

    /// @return Number of open pages; zero when reset could not reopen one.
    [[nodiscard]] int page_count() const;

    /// Drops every page and starts over on an empty one, so the atlas can be
    /// refilled once it ran out of room. Only safe at a frame boundary, where
    /// no recorded geometry still refers to the old pages.
    void reset();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_ATLAS_H
