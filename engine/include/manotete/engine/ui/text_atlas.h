#ifndef MANOTETE_ENGINE_UI_TEXT_ATLAS_H
#define MANOTETE_ENGINE_UI_TEXT_ATLAS_H

#include <cstdint>
#include <memory>
#include <span>

#include "manotete/engine/gpu/renderer.h"

namespace manotete::engine::ui {
/// One glyph inside the distance-field atlas with its metrics in em.
struct text_glyph {
    int page = -1;
    float u0 = 0.0F;
    float v0 = 0.0F;
    float u1 = 0.0F;
    float v1 = 0.0F;
    float width = 0.0F;
    float height = 0.0F;
    float bearing_x = 0.0F;
    float bearing_y = 0.0F;
    float advance = 0.0F;
    bool visible = false;
};

/// Where a reserved glyph landed on an atlas page; packed so a caller cannot
/// mix the three plain integers up.
struct atlas_slot {
    int page = -1;
    int x = 0;
    int y = 0;
};

/// The size of one glyph image in texels; packed so a width can never land in
/// the height slot.
struct texel_extent {
    int width = 0;
    int height = 0;
};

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
