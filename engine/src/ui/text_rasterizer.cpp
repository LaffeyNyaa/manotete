#include "manotete/engine/ui/text_rasterizer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H

#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/sdf_field.h"

namespace manotete::engine::ui {
namespace {
constexpr int bake_pixels_per_em = 48;
constexpr int spread_texels = 6;
constexpr std::uint32_t missing_codepoint = 0x003FU;
} // namespace

struct text_rasterizer::impl {
    /** One opened face with the vertical metrics read once at the bake size. */
    struct slot {
        FT_Face face = nullptr;
        float ascent = 0.0F;
        float descent = 0.0F;
    };

    FT_Library library = nullptr;

    /** Kept alive because every face reads its glyphs straight out of the
        shared bytes instead of a private copy. */
    std::shared_ptr<const font_set> fonts;

    std::vector<slot> slots;
    std::vector<const font_blob *> opened;
    std::optional<std::size_t> body;
    std::optional<std::size_t> title;
    std::optional<std::size_t> fallback;

    impl() = default;

    ~impl() {
        for (slot &entry : slots) {
            if (entry.face != nullptr) {
                FT_Done_Face(entry.face);
            }
        }

        if (library != nullptr) {
            FT_Done_FreeType(library);
        }
    }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    std::optional<std::size_t>
    open(const std::shared_ptr<const font_blob> &blob) {
        if (blob == nullptr || library == nullptr) {
            return {};
        }

        const auto found = std::ranges::find(opened, blob.get());

        if (found != opened.end()) {
            return static_cast<std::size_t>(
                std::distance(opened.begin(), found));
        }

        // Reserved before the face exists: an allocation failure after
        // FT_New_Memory_Face would otherwise leak it.
        slots.reserve(slots.size() + 1);
        opened.reserve(opened.size() + 1);

        FT_Face face = nullptr;

        const FT_Error error = FT_New_Memory_Face(
            library, blob->bytes.data(),
            static_cast<FT_Long>(blob->bytes.size()), 0, &face);

        if (error != 0) {
            return {};
        }

        FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(bake_pixels_per_em));

        const auto unit = static_cast<float>(bake_pixels_per_em);

        slot entry;
        entry.face = face;

        entry.ascent =
            static_cast<float>(face->size->metrics.ascender) / 64.0F / unit;

        entry.descent =
            -static_cast<float>(face->size->metrics.descender) / 64.0F / unit;

        slots.push_back(entry);
        opened.push_back(blob.get());
        return slots.size() - 1;
    }

    [[nodiscard]] std::optional<std::size_t> slot_for(font_face face) const {
        if (face == font_face::Title && title.has_value()) {
            return title;
        }

        return body;
    }

    /** A resolved bake target: the face to draw from and the glyph index
        inside it. */
    struct face_glyph {
        FT_Face face = nullptr;
        FT_UInt index = 0;
    };

    /** Picks the face that shows `codepoint`, preferring the fallback face for
        a glyph the requested one lacks. */
    [[nodiscard]] std::optional<face_glyph>
    resolve(font_face face, std::uint32_t codepoint) const {
        const std::optional<std::size_t> selected = slot_for(face);

        if (!selected.has_value()) {
            return {};
        }

        face_glyph picked;
        picked.face = slots.at(*selected).face;
        picked.index = FT_Get_Char_Index(picked.face, codepoint);

        if (picked.index == 0 && fallback.has_value() && fallback != selected) {
            const FT_UInt found =
                FT_Get_Char_Index(slots.at(*fallback).face, codepoint);

            if (found != 0) {
                picked.face = slots.at(*fallback).face;
                picked.index = found;
            }
        }

        return picked;
    }
};

text_rasterizer::text_rasterizer(std::shared_ptr<const font_set> fonts)
    : impl_(std::make_unique<impl>()) {
    if (fonts == nullptr) {
        throw std::runtime_error("no usable system font was found");
    }

    if (FT_Init_FreeType(&impl_->library) != 0) {
        throw std::runtime_error("failed to initialize freetype");
    }

    impl_->fonts = std::move(fonts);
    impl_->body = impl_->open(impl_->fonts->body);
    impl_->title = impl_->open(impl_->fonts->title);
    impl_->fallback = impl_->open(impl_->fonts->fallback);

    if (!impl_->body.has_value()) {
        throw std::runtime_error("no usable system font was found");
    }
}

text_rasterizer::~text_rasterizer() = default;

text_rasterizer::text_rasterizer(text_rasterizer &&rasterizer) noexcept =
    default;

text_rasterizer &
text_rasterizer::operator=(text_rasterizer &&rasterizer) noexcept = default;

float text_rasterizer::ascent_em(font_face face) const {
    const std::optional<std::size_t> selected = impl_->slot_for(face);
    return selected.has_value() ? impl_->slots.at(*selected).ascent : 0.0F;
}

float text_rasterizer::descent_em(font_face face) const {
    const std::optional<std::size_t> selected = impl_->slot_for(face);
    return selected.has_value() ? impl_->slots.at(*selected).descent : 0.0F;
}

font_face text_rasterizer::canonical_face(font_face face) const {
    if (face != font_face::Title) {
        return font_face::Body;
    }

    const bool shared =
        !impl_->title.has_value() || impl_->title == impl_->body;

    return shared ? font_face::Body : font_face::Title;
}

bool text_rasterizer::bake(font_face face, std::uint32_t codepoint,
                           baked_glyph &out) {
    impl &state = *impl_;

    out = baked_glyph{};
    out.face = face;
    out.codepoint = codepoint;

    const std::optional<impl::face_glyph> resolved =
        state.resolve(face, codepoint);

    if (!resolved.has_value()) {
        return false;
    }

    FT_Face selected = resolved->face;
    const FT_UInt index = resolved->index;

    if (index == 0) {
        if (codepoint == missing_codepoint) {
            out.advance = 0.5F;
            return true;
        }

        baked_glyph substitute;

        if (!bake(face, missing_codepoint, substitute)) {
            return false;
        }

        out = std::move(substitute);
        out.face = face;
        out.codepoint = codepoint;

        return true;
    }

    if (FT_Load_Glyph(selected, index, FT_LOAD_RENDER | FT_LOAD_NO_HINTING) !=
        0) {
        out.advance = 0.5F;
        return true;
    }

    const FT_GlyphSlot slot = selected->glyph;
    const auto unit = static_cast<float>(bake_pixels_per_em);

    out.advance = static_cast<float>(slot->advance.x) / 64.0F / unit;

    const FT_Bitmap &bitmap = slot->bitmap;

    if (bitmap.width == 0 || bitmap.rows == 0) {
        return true;
    }

    const int width = static_cast<int>(bitmap.width);
    const int height = static_cast<int>(bitmap.rows);
    const int padded_width = width + (spread_texels * 2);
    const int padded_height = height + (spread_texels * 2);

    std::vector<std::uint8_t> coverage(
        static_cast<std::size_t>(padded_width) *
            static_cast<std::size_t>(padded_height),
        0);

    const std::span<std::uint8_t> surface{coverage};

    for (int row = 0; row < height; ++row) {
        const auto stride = static_cast<std::size_t>(
            bitmap.pitch >= 0 ? bitmap.pitch : -bitmap.pitch);

        const auto source_row = static_cast<std::size_t>(
            bitmap.pitch >= 0 ? row : height - 1 - row);

        const std::span<const std::uint8_t> bytes{
            bitmap.buffer, stride * static_cast<std::size_t>(height)};

        const std::span<std::uint8_t> target =
            surface.subspan((static_cast<std::size_t>(row + spread_texels) *
                             static_cast<std::size_t>(padded_width)) +
                                static_cast<std::size_t>(spread_texels),
                            static_cast<std::size_t>(width));

        std::ranges::copy(
            bytes.subspan(source_row * stride, static_cast<std::size_t>(width)),
            target.begin());
    }

    distance_field field = build_distance_field(
        coverage, {.width = padded_width, .height = padded_height},
        spread_texels);

    out.texel_width = padded_width;
    out.texel_height = padded_height;
    out.width = static_cast<float>(padded_width) / unit;
    out.height = static_cast<float>(padded_height) / unit;

    out.bearing_x =
        static_cast<float>(slot->bitmap_left - spread_texels) / unit;

    out.bearing_y = static_cast<float>(slot->bitmap_top + spread_texels) / unit;
    out.texels = std::move(field.texels);
    out.visible = true;

    return true;
}

float text_rasterizer::advance_em(font_face face, std::uint32_t codepoint) {
    const std::optional<impl::face_glyph> resolved =
        impl_->resolve(face, codepoint);

    if (!resolved.has_value()) {
        return 0.5F;
    }

    if (resolved->index == 0) {
        if (codepoint == missing_codepoint) {
            return 0.5F;
        }

        return advance_em(face, missing_codepoint);
    }

    if (FT_Load_Glyph(resolved->face, resolved->index, FT_LOAD_NO_HINTING) !=
        0) {
        return 0.5F;
    }

    return static_cast<float>(resolved->face->glyph->advance.x) / 64.0F /
           static_cast<float>(bake_pixels_per_em);
}
} // namespace manotete::engine::ui
