#ifndef MANOTETE_ENGINE_UI_TEXT_ATLAS_H
#define MANOTETE_ENGINE_UI_TEXT_ATLAS_H

#include <cstdint>
#include <memory>
#include <span>

#include "manotete/engine/gpu/renderer.h"

namespace manotete::engine::ui {
/** One glyph inside the distance-field atlas with its metrics in em. */
struct text_glyph {
    int page = -1;
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 0.0f;
    float v1 = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float bearing_x = 0.0f;
    float bearing_y = 0.0f;
    float advance = 0.0f;
    bool visible = false;
};

/** Where a reserved glyph landed on an atlas page; packed so a caller cannot
    mix the three plain integers up. */
struct atlas_slot {
    int page = -1;
    int x = 0;
    int y = 0;
};

/** Packs glyph distance fields into square pages of one single-channel texture,
    so a single glyph serves every dp size the interface draws. */
class text_atlas {
  public:
    /** Side length in texels of every page. */
    static constexpr int page_size = 2048;

    /** Throws std::runtime_error when the first page cannot be created. */
    explicit text_atlas(gpu::renderer &gpu);

    ~text_atlas();
    text_atlas(text_atlas &&atlas) noexcept;
    text_atlas &operator=(text_atlas &&atlas) noexcept;
    text_atlas(const text_atlas &) = delete;
    text_atlas &operator=(const text_atlas &) = delete;

    /** Whether a glyph this many texels wide and tall has room on a page at
        all; one that does not must never be retried. */
    static bool holds(int width, int height);

    /** Reserves room for a glyph this many texels wide and tall, opening a new
        page when the current ones are full; false when the atlas is full. */
    bool reserve(int width, int height, atlas_slot &slot);

    void upload(const atlas_slot &slot, int width, int height,
                std::span<const std::uint8_t> texels);

    [[nodiscard]] gpu::texture_id texture(int page) const;

    /** How many pages exist; zero after a `reset` that could not reopen one. */
    [[nodiscard]] int page_count() const;

    /** Drops every page and starts over on an empty one, so the atlas can be
        refilled once it ran out of room. Only safe at a frame boundary, where
        no recorded geometry still refers to the old pages. */
    void reset();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_ATLAS_H
