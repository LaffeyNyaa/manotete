#include "manotete/engine/ui/text_atlas.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

static const int MANO_ATLAS_GLYPH_PADDING = 1;
static const int MANO_ATLAS_MAXIMUM_PAGES = 8;

typedef struct {
    mano_texture_id_t texture;
    int cursor_x;
    int cursor_y;
    int shelf_height;
} mano_atlas_page_t;

struct mano_text_atlas {
    mano_renderer_t *gpu;
    mano_atlas_page_t *pages;
    size_t page_count;
    size_t page_capacity;
};

static bool open_page(mano_text_atlas_t *atlas) {
    const size_t side = (size_t)MANO_TEXT_ATLAS_PAGE_SIZE;
    const size_t blank_size = side * side;

    if (atlas->page_count == atlas->page_capacity) {
        const size_t capacity =
            atlas->page_capacity == 0U ? 4U : atlas->page_capacity * 2U;

        mano_atlas_page_t *pages = (mano_atlas_page_t *)realloc(
            atlas->pages, capacity * sizeof(mano_atlas_page_t));

        if (pages == NULL) {
            return false;
        }

        atlas->pages = pages;
        atlas->page_capacity = capacity;
    }

    uint8_t *blank = (uint8_t *)calloc(blank_size, 1U);

    if (blank == NULL) {
        return false;
    }

    const mano_pixel_size_t surface = {MANO_TEXT_ATLAS_PAGE_SIZE,
                                       MANO_TEXT_ATLAS_PAGE_SIZE};

    const mano_texture_id_t texture =
        mano_renderer_texture_create_r8(atlas->gpu, blank, surface);

    free(blank);

    if (texture == MANO_TEXTURE_NONE) {
        return false;
    }

    mano_atlas_page_t *page = &atlas->pages[atlas->page_count];

    page->texture = texture;
    page->cursor_x = 0;
    page->cursor_y = 0;
    page->shelf_height = 0;
    atlas->page_count += 1U;
    return true;
}

static void release_pages(mano_text_atlas_t *atlas) {
    for (size_t index = 0; index < atlas->page_count; ++index) {
        if (atlas->pages[index].texture != MANO_TEXTURE_NONE) {
            mano_renderer_texture_destroy(atlas->gpu,
                                          atlas->pages[index].texture);
        }
    }

    atlas->page_count = 0U;
}

mano_status_t mano_text_atlas_create(mano_renderer_t *gpu,
                                     mano_text_atlas_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    if (gpu == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_text_atlas_t *atlas =
        (mano_text_atlas_t *)calloc(1U, sizeof(mano_text_atlas_t));

    if (atlas == NULL) {
        return MANO_ERR_ALLOC;
    }

    atlas->gpu = gpu;

    if (!open_page(atlas)) {
        mano_text_atlas_destroy(atlas);
        return MANO_ERR_STATE;
    }

    *out = atlas;
    return MANO_OK;
}

void mano_text_atlas_destroy(mano_text_atlas_t *atlas) {
    if (atlas == NULL) {
        return;
    }

    release_pages(atlas);
    free(atlas->pages);
    free(atlas);
}

bool mano_text_atlas_holds(mano_texel_extent_t extent) {
    const int padding = MANO_ATLAS_GLYPH_PADDING * 2;

    return extent.width + padding <= MANO_TEXT_ATLAS_PAGE_SIZE &&
           extent.height + padding <= MANO_TEXT_ATLAS_PAGE_SIZE;
}

mano_status_t mano_text_atlas_reserve(mano_text_atlas_t *atlas,
                                      mano_texel_extent_t extent,
                                      mano_atlas_slot_t *slot) {
    if (atlas == NULL || slot == NULL) {
        return MANO_ERR_INVALID;
    }

    const int padding = MANO_ATLAS_GLYPH_PADDING;
    const int needed_width = extent.width + (padding * 2);
    const int needed_height = extent.height + (padding * 2);

    if (!mano_text_atlas_holds(extent)) {
        return MANO_ERR_INVALID;
    }

    for (size_t index = 0; index < atlas->page_count; ++index) {
        mano_atlas_page_t *candidate = &atlas->pages[index];

        if (candidate->cursor_x + needed_width > MANO_TEXT_ATLAS_PAGE_SIZE) {
            candidate->cursor_x = 0;
            candidate->cursor_y += candidate->shelf_height;
            candidate->shelf_height = 0;
        }

        if (candidate->cursor_y + needed_height <= MANO_TEXT_ATLAS_PAGE_SIZE) {
            slot->x = candidate->cursor_x + padding;
            slot->y = candidate->cursor_y + padding;
            candidate->cursor_x += needed_width;

            if (needed_height > candidate->shelf_height) {
                candidate->shelf_height = needed_height;
            }

            slot->page = (int)index;
            return MANO_OK;
        }
    }

    if ((int)atlas->page_count >= MANO_ATLAS_MAXIMUM_PAGES) {
        return MANO_ERR_STATE;
    }

    // An atlas that cannot grow is the same "full" answer as a refused page.
    if (!open_page(atlas)) {
        return MANO_ERR_STATE;
    }

    mano_atlas_page_t *created = &atlas->pages[atlas->page_count - 1U];

    slot->x = padding;
    slot->y = padding;
    created->cursor_x = needed_width;
    created->shelf_height = needed_height;
    slot->page = (int)atlas->page_count - 1;
    return MANO_OK;
}

void mano_text_atlas_upload(mano_text_atlas_t *atlas, mano_atlas_slot_t slot,
                            mano_texel_extent_t extent, const uint8_t *texels,
                            size_t texels_size) {
    if (atlas == NULL || slot.page < 0 ||
        (size_t)slot.page >= atlas->page_count || texels == NULL ||
        texels_size == 0U) {
        return;
    }

    const mano_texture_rect_t region = {slot.x, slot.y, (uint32_t)extent.width,
                                        (uint32_t)extent.height};

    mano_renderer_texture_update_r8(
        atlas->gpu, atlas->pages[(size_t)slot.page].texture, region, texels);
}

mano_texture_id_t mano_text_atlas_texture(const mano_text_atlas_t *atlas,
                                          int page) {
    if (atlas == NULL || page < 0 || (size_t)page >= atlas->page_count) {
        return MANO_TEXTURE_NONE;
    }

    return atlas->pages[(size_t)page].texture;
}

int mano_text_atlas_page_count(const mano_text_atlas_t *atlas) {
    return atlas == NULL ? 0 : (int)atlas->page_count;
}

void mano_text_atlas_reset(mano_text_atlas_t *atlas) {
    if (atlas == NULL) {
        return;
    }

    release_pages(atlas);

    // A page that cannot be recreated leaves the atlas empty; text bakes again
    // on demand and every later frame retries, so no frame has to be lost.
    if (!open_page(atlas)) {
        release_pages(atlas);
    }
}
