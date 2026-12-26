#include "manotete/engine/ui/text_atlas.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"

namespace manotete::engine::ui {
namespace {
constexpr int glyph_padding = 1;
constexpr int maximum_pages = 8;
} // namespace

struct text_atlas::impl {
    /// One atlas texture and the shelf cursor that hands out the next slot.
    struct atlas_page {
        gpu::texture_id texture = gpu::texture_none;
        int cursor_x = 0;
        int cursor_y = 0;
        int shelf_height = 0;
    };

    gpu::renderer *gpu = nullptr;
    std::vector<atlas_page> pages;

    explicit impl(gpu::renderer &target) : gpu(&target) {
        if (!open_page()) {
            throw std::runtime_error(
                "failed to create the glyph atlas texture");
        }
    }

    ~impl() { release_pages(); }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    void release_pages() {
        for (atlas_page &page : pages) {
            if (page.texture != gpu::texture_none) {
                gpu->texture_destroy(page.texture);
            }
        }

        pages.clear();
    }

    /// Reports failure instead of throwing so `reserve` and `reset` can treat a
    /// page that will not open as the degraded state the docs describe.
    bool open_page() {
        const std::vector<std::uint8_t> blank(
            static_cast<std::size_t>(text_atlas::page_size) *
                static_cast<std::size_t>(text_atlas::page_size),
            0);

        pages.reserve(pages.size() + 1);

        atlas_page page;

        page.texture = gpu->texture_create_r8(
            blank.data(),
            {.width = text_atlas::page_size, .height = text_atlas::page_size});

        if (page.texture == gpu::texture_none) {
            return false;
        }

        pages.push_back(page);

        return true;
    }
};

text_atlas::text_atlas(gpu::renderer &gpu)
    : impl_(std::make_unique<impl>(gpu)) {}

text_atlas::~text_atlas() = default;

text_atlas::text_atlas(text_atlas &&atlas) noexcept = default;

text_atlas &text_atlas::operator=(text_atlas &&atlas) noexcept = default;

bool text_atlas::holds(const texel_extent &extent) {
    return extent.width + (glyph_padding * 2) <= page_size &&
           extent.height + (glyph_padding * 2) <= page_size;
}

bool text_atlas::reserve(const texel_extent &extent, atlas_slot &slot) {
    const int needed_width = extent.width + (glyph_padding * 2);
    const int needed_height = extent.height + (glyph_padding * 2);

    if (!holds(extent)) {
        return false;
    }

    for (std::size_t index = 0; index < impl_->pages.size(); ++index) {
        impl::atlas_page &candidate = impl_->pages.at(index);

        if (candidate.cursor_x + needed_width > page_size) {
            candidate.cursor_x = 0;
            candidate.cursor_y += candidate.shelf_height;
            candidate.shelf_height = 0;
        }

        if (candidate.cursor_y + needed_height <= page_size) {
            slot.x = candidate.cursor_x + glyph_padding;
            slot.y = candidate.cursor_y + glyph_padding;
            candidate.cursor_x += needed_width;

            candidate.shelf_height =
                std::max(candidate.shelf_height, needed_height);

            slot.page = static_cast<int>(index);

            return true;
        }
    }

    if (static_cast<int>(impl_->pages.size()) >= maximum_pages) {
        return false;
    }

    // The vector operations in `open_page` may still report exhausted memory,
    // and an atlas that cannot grow is the same "full" answer as a refused
    // page.
    bool opened = false;

    try {
        opened = impl_->open_page();
    } catch (const std::exception &) {
        return false;
    }

    if (!opened) {
        return false;
    }

    impl::atlas_page &created = impl_->pages.back();

    slot.x = glyph_padding;
    slot.y = glyph_padding;
    created.cursor_x = needed_width;
    created.shelf_height = needed_height;
    slot.page = static_cast<int>(impl_->pages.size()) - 1;

    return true;
}

void text_atlas::upload(const atlas_slot &slot, const texel_extent &extent,
                        std::span<const std::uint8_t> texels) {
    if (slot.page < 0 ||
        std::cmp_greater_equal(slot.page, impl_->pages.size()) ||
        texels.empty()) {
        return;
    }

    impl_->gpu->texture_update_r8(
        impl_->pages.at(static_cast<std::size_t>(slot.page)).texture,
        {
            .x = slot.x,
            .y = slot.y,
            .width = static_cast<std::uint32_t>(extent.width),
            .height = static_cast<std::uint32_t>(extent.height),
        },
        texels.data());
}

gpu::texture_id text_atlas::texture(int page) const {
    if (page < 0 || std::cmp_greater_equal(page, impl_->pages.size())) {
        return gpu::texture_none;
    }

    return impl_->pages.at(static_cast<std::size_t>(page)).texture;
}

int text_atlas::page_count() const {
    return static_cast<int>(impl_->pages.size());
}

void text_atlas::reset() {
    impl_->release_pages();

    // A page that cannot be recreated leaves the atlas empty; text bakes again
    // on demand and every later frame retries, so no frame has to be lost.
    try {
        impl_->open_page();
    } catch (const std::exception &) {
        // An allocation that failed halfway must not leave a page behind whose
        // texture the atlas has already lost track of.
        impl_->release_pages();
    }
}
} // namespace manotete::engine::ui
