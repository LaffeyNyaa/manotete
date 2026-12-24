#ifndef MANOTETE_ENGINE_UI_TEXT_RASTERIZER_H
#define MANOTETE_ENGINE_UI_TEXT_RASTERIZER_H

#include <cstdint>
#include <memory>
#include <vector>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
struct font_set;

/// Pixels one em covers when a glyph is baked; every rasterizer and the disk
/// cache of baked glyphs share this one decision.
inline constexpr int bake_pixels_per_em = 48;

/// Distance-field texels carried on each side of a glyph bitmap; the atlas pads
/// its slots by the same amount.
inline constexpr int spread_texels = 6;

/// One glyph rasterized at the bake size: its distance field texels plus its
/// metrics, all in em so any dp size can be laid out from them.
struct baked_glyph {
    font_face face = font_face::Body;
    std::uint32_t codepoint = 0;
    bool visible = false;
    float advance = 0.0F;
    float width = 0.0F;
    float height = 0.0F;
    float bearing_x = 0.0F;
    float bearing_y = 0.0F;
    int texel_width = 0;
    int texel_height = 0;
    std::vector<std::uint8_t> texels;
};

/// Rasterizes glyphs into distance fields on the calling thread. The font files
/// are read once and shared, so several rasterizers on several threads cost one
/// copy of each face instead of one per instance.
class text_rasterizer {
  public:
    /// @throws std::runtime_error when `fonts` has no usable body face.
    /// @throws std::bad_alloc on failure.
    explicit text_rasterizer(std::shared_ptr<const font_set> fonts);

    ~text_rasterizer();
    text_rasterizer(text_rasterizer &&rasterizer) noexcept;
    text_rasterizer &operator=(text_rasterizer &&rasterizer) noexcept;
    text_rasterizer(const text_rasterizer &) = delete;
    text_rasterizer &operator=(const text_rasterizer &) = delete;

    /// @return Ascent above the baseline, in em.
    [[nodiscard]] float ascent_em(font_face face) const;

    /// @return Descent below the baseline, in em.
    [[nodiscard]] float descent_em(font_face face) const;

    /// Rasterizes one glyph, falling back to the fallback face and then to a
    /// question mark the requested face cannot show.
    /// @throws std::bad_alloc when a container or string grows.
    bool bake(font_face face, std::uint32_t codepoint, baked_glyph &out);

    /// @return Glyph advance in em, measured without rasterizing.
    float advance_em(font_face face, std::uint32_t codepoint);

    /// The face whose glyphs a role actually draws: when the device has no
    /// distinct title font, both roles resolve to the body face and share one
    /// set of baked glyphs and atlas texels instead of two.
    [[nodiscard]] font_face canonical_face(font_face face) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_RASTERIZER_H
