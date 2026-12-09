#include "manotete/engine/ui/text_atlas.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace manotete::engine::ui {

namespace {

constexpr int glyph_padding = 1;
constexpr int maximum_pages = 8;

struct atlas_page {
    gpu::texture_id texture = gpu::texture_none;
    int cursor_x = 0;
    int cursor_y = 0;
    int shelf_height = 0;
};

} // namespace

struct text_atlas::impl {
    gpu::renderer *gpu = nullptr;
    std::vector<atlas_page> pages;

    explicit impl(gpu::renderer &target) : gpu(&target) { open_page(); }

    ~impl() { release_pages(); }

    void release_pages() {
        for (atlas_page &page : pages) {
            if (page.texture != gpu::texture_none) {
                gpu->texture_destroy(page.texture);
            }
        }

        pages.clear();
    }

    void open_page() {
        const std::vector<std::uint8_t> blank(
            static_cast<std::size_t>(text_atlas::page_size) *
                static_cast<std::size_t>(text_atlas::page_size),
            0);

        pages.reserve(pages.size() + 1);

        atlas_page page;

        page.texture = gpu->texture_create_r8(
            blank.data(), static_cast<std::uint32_t>(text_atlas::page_size),
            static_cast<std::uint32_t>(text_atlas::page_size));

        if (page.texture == gpu::texture_none) {
            throw std::runtime_error(
                "failed to create the glyph atlas texture");
        }

        pages.push_back(page);
    }
};

text_atlas::text_atlas(gpu::renderer &gpu)
    : impl_(std::make_unique<impl>(gpu)) {}

text_atlas::~text_atlas() = default;

text_atlas::text_atlas(text_atlas &&atlas) noexcept = default;

text_atlas &text_atlas::operator=(text_atlas &&atlas) noexcept = default;

bool text_atlas::holds(int width, int height) {
    return width + glyph_padding * 2 <= page_size &&
           height + glyph_padding * 2 <= page_size;
}

bool text_atlas::reserve(int width, int height, int &page, int &x, int &y) {
    const int needed_width = width + glyph_padding * 2;
    const int needed_height = height + glyph_padding * 2;

    if (!holds(width, height)) {
        return false;
    }

    for (std::size_t index = 0; index < impl_->pages.size(); ++index) {
        atlas_page &candidate = impl_->pages[index];

        if (candidate.cursor_x + needed_width > page_size) {
            candidate.cursor_x = 0;
            candidate.cursor_y += candidate.shelf_height;
            candidate.shelf_height = 0;
        }

        if (candidate.cursor_y + needed_height <= page_size) {
            x = candidate.cursor_x + glyph_padding;
            y = candidate.cursor_y + glyph_padding;
            candidate.cursor_x += needed_width;

            candidate.shelf_height =
                std::max(candidate.shelf_height, needed_height);

            page = static_cast<int>(index);

            return true;
        }
    }

    if (static_cast<int>(impl_->pages.size()) >= maximum_pages) {
        return false;
    }

    try {
        impl_->open_page();
    } catch (const std::exception &) {
        return false;
    }

    atlas_page &created = impl_->pages.back();

    x = glyph_padding;
    y = glyph_padding;
    created.cursor_x = needed_width;
    created.shelf_height = needed_height;
    page = static_cast<int>(impl_->pages.size()) - 1;

    return true;
}

void text_atlas::upload(int page, int x, int y, int width, int height,
                        const std::uint8_t *texels) {
    if (page < 0 || page >= static_cast<int>(impl_->pages.size()) ||
        texels == nullptr) {
        return;
    }

    impl_->gpu->texture_update_r8(
        impl_->pages[static_cast<std::size_t>(page)].texture, x, y,
        static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height),
        texels);
}

gpu::texture_id text_atlas::texture(int page) const {
    if (page < 0 || page >= static_cast<int>(impl_->pages.size())) {
        return gpu::texture_none;
    }

    return impl_->pages[static_cast<std::size_t>(page)].texture;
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
    }
}

} // namespace manotete::engine::ui
