#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/font_bake_store.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/glyph_cache.h"
#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_atlas.h"
#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_prebaker.h"
#include "manotete/engine/ui/text_rasterizer.h"
#include "manotete/engine/ui/text_unicode.h"

static const char INTERFACE_SYMBOLS[] =
    "\xC3\x97\xC3\xB7\xC2\xB1\xC2\xB0\xC2\xB7\xE2\x80\x94\xE2\x80\x93"
    "\xE2\x80\xA6\xE2\x80\x98\xE2\x80\x99\xE2\x80\x9C\xE2\x80\x9D"
    "\xC2\xAB\xC2\xBB\xE2\x80\xBB\xE2\x86\x90\xE2\x86\x92\xE2\x86\x91"
    "\xE2\x86\x93\xE2\x96\xB2\xE2\x96\xBC\xE2\x97\x80\xE2\x96\xB6"
    "\xE2\x97\x8F\xE2\x97\x8B\xE2\x96\xA0\xE2\x96\xA1\xE2\x98\x85"
    "\xE2\x98\x86\xE2\x9C\x93\xEF\xBD\x9E";

static const mano_font_face_t BAKED_FACES[] = {
    MANO_FONT_FACE_BODY,
    MANO_FONT_FACE_TITLE,
};

static int compare_u32(const void *left, const void *right) {
    const uint32_t a = *(const uint32_t *)left;
    const uint32_t b = *(const uint32_t *)right;
    return a < b ? -1 : (a > b ? 1 : 0);
}

static void release_layout_slots(mano_text_engine_state_t *state) {
    if (state->layouts == NULL) {
        return;
    }

    for (size_t index = 0U; index < MANO_TEXT_MAX_CACHE_ENTRIES; ++index) {
        if (state->layouts[index] != NULL) {
            mano_text_layout_release(&state->layouts[index]->layout);
            free(state->layouts[index]);
            state->layouts[index] = NULL;
        }
    }

    free(state->layouts);
    state->layouts = NULL;
}

mano_status_t mano_text_engine_state_create(mano_renderer_t *target,
                                            mano_text_engine_state_t *out) {
    if (target == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_text_engine_state_t state = {0};
    state.scale = 1.0F;
    state.glyph_clock = 0U;
    state.layout_clock = 0U;
    mano_font_set_init(&state.fonts);

    if (mano_load_font_set(&state.fonts) != MANO_OK ||
        mano_text_rasterizer_create(&state.fonts, &state.rasterizer) !=
            MANO_OK ||
        mano_text_atlas_create(target, &state.atlas) != MANO_OK) {
        mano_text_engine_state_release(&state);
        return MANO_ERR_STATE;
    }

    const int cores = SDL_GetNumLogicalCPUCores();
    const int workers = cores - 1 < 1 ? 1 : (cores - 1 > 4 ? 4 : cores - 1);

    state.prebaker = mano_text_prebaker_create(workers, &state.fonts);
    state.bake_cache = mano_font_bake_store_create_cache(&state.fonts);

    state.layouts = (mano_layout_cache_entry_t **)calloc(
        MANO_TEXT_MAX_CACHE_ENTRIES, sizeof(mano_layout_cache_entry_t *));

    if (state.prebaker == NULL || state.bake_cache == NULL ||
        state.layouts == NULL) {
        mano_text_engine_state_release(&state);
        return MANO_ERR_ALLOC;
    }

    *out = state;
    return MANO_OK;
}

void mano_text_engine_state_release(mano_text_engine_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_text_prebaker_destroy(state->prebaker);
    mano_text_rasterizer_destroy(state->rasterizer);
    mano_text_atlas_destroy(state->atlas);
    mano_font_bake_cache_destroy(state->bake_cache);
    free(state->glyphs);
    free(state->prebake_codepoints);
    release_layout_slots(state);
    mano_font_set_release(&state->fonts);
    memset(state, 0, sizeof(*state));
}

const mano_text_glyph_t *
mano_text_engine_state_bake_glyph(mano_text_engine_state_t *state,
                                  mano_font_face_t face, uint32_t codepoint) {
    if (state == NULL || state->rasterizer == NULL) {
        return NULL;
    }

    const uint64_t key = mano_glyph_key(face, codepoint);
    size_t index = 0U;

    for (; index < state->glyph_count; ++index) {
        if (state->glyphs[index].key == key) {
            state->glyphs[index].used = ++state->glyph_clock;
            return &state->glyphs[index].glyph;
        }
    }

    // The advance comes from metrics alone, so the layout is final at once and
    // only the image is still missing: the glyph appears a frame or two later
    // instead of stalling the frame that first printed it.
    mano_text_glyph_t placeholder = {0};
    placeholder.page = -1;

    placeholder.advance =
        mano_text_rasterizer_advance_em(state->rasterizer, face, codepoint);

    mano_text_prebaker_request(state->prebaker, face, codepoint);

    (void)mano_glyph_cache_finish(state, key, &placeholder, false);

    for (index = 0U; index < state->glyph_count; ++index) {
        if (state->glyphs[index].key == key) {
            return &state->glyphs[index].glyph;
        }
    }

    return NULL;
}

const mano_text_glyph_t *
mano_text_engine_state_bake_glyph_now(mano_text_engine_state_t *state,
                                      mano_font_face_t face,
                                      uint32_t codepoint) {
    if (state == NULL || state->rasterizer == NULL) {
        return NULL;
    }

    const uint64_t key = mano_glyph_key(face, codepoint);

    for (size_t index = 0U; index < state->glyph_count; ++index) {
        if (state->glyphs[index].key == key) {
            state->glyphs[index].used = ++state->glyph_clock;
            return &state->glyphs[index].glyph;
        }
    }

    mano_baked_glyph_t baked;
    mano_baked_glyph_init(&baked);
    baked.face = face;
    baked.codepoint = codepoint;
    baked.advance = 0.5F;

    if (!mano_text_rasterizer_bake(state->rasterizer, face, codepoint,
                                   &baked)) {
        baked.visible = false;
    }

    (void)mano_glyph_cache_store_baked(state, &baked, true);
    mano_baked_glyph_release(&baked);

    for (size_t index = 0U; index < state->glyph_count; ++index) {
        if (state->glyphs[index].key == key) {
            return &state->glyphs[index].glyph;
        }
    }

    return NULL;
}

float mano_text_engine_state_advance_of(mano_text_engine_state_t *state,
                                        mano_font_face_t face,
                                        uint32_t codepoint, float size) {
    const mano_text_glyph_t *glyph =
        mano_text_engine_state_bake_glyph(state, face, codepoint);

    return glyph != NULL ? glyph->advance * size : 0.5F * size;
}

float mano_text_engine_state_natural_line_height(
    const mano_text_engine_state_t *state, mano_font_face_t face, float size) {
    if (state == NULL || state->rasterizer == NULL) {
        return size * MANO_TEXT_WIDE_LINE_RATIO;
    }

    const float height =
        (mano_text_rasterizer_ascent_em(state->rasterizer, face) +
         mano_text_rasterizer_descent_em(state->rasterizer, face)) *
        size;

    return height > size * MANO_TEXT_WIDE_LINE_RATIO
               ? height
               : size * MANO_TEXT_WIDE_LINE_RATIO;
}

void mano_text_engine_state_drain_glyphs(mano_text_engine_state_t *state,
                                         uint64_t budget_microseconds) {
    if (state == NULL || state->prebaker == NULL) {
        return;
    }

    const uint64_t started = SDL_GetTicksNS();

    for (;;) {
        size_t packed = 0U;

        while (packed < MANO_GLYPH_PACK_BATCH) {
            mano_baked_glyph_t baked;
            mano_baked_glyph_init(&baked);

            if (!mano_text_prebaker_take(state->prebaker, &baked)) {
                break;
            }

            (void)mano_glyph_cache_store_baked(state, &baked, true);
            mano_baked_glyph_release(&baked);

            if (state->prebake_done < state->prebake_total) {
                state->prebake_done += 1U;
            }

            packed += 1U;
        }

        if (packed == 0U) {
            break;
        }

        const uint64_t elapsed = (SDL_GetTicksNS() - started) / 1000ULL;

        if (elapsed >= budget_microseconds) {
            break;
        }
    }

    mano_glyph_cache_settle(state);
}

void mano_text_engine_state_queue_prebake(mano_text_engine_state_t *state,
                                          const uint32_t *codepoints,
                                          size_t count) {
    if (state == NULL || state->prebaker == NULL || state->bake_cache == NULL) {
        return;
    }

    size_t capacity = count + 95U + 64U;
    uint32_t *queue = (uint32_t *)malloc(capacity * sizeof(uint32_t));

    if (queue == NULL) {
        return;
    }

    size_t queued = 0U;

    for (size_t index = 0U; index < count; ++index) {
        queue[queued++] = codepoints[index];
    }

    for (uint32_t code = 0x20U; code < 0x7FU; ++code) {
        queue[queued++] = code;
    }

    for (size_t at = 0U; at < sizeof(INTERFACE_SYMBOLS) - 1U;) {
        const mano_utf8_codepoint_t decoded = mano_utf8_decode(
            INTERFACE_SYMBOLS, sizeof(INTERFACE_SYMBOLS) - 1U, at);

        queue[queued++] = decoded.code;
        at += decoded.length;
    }

    qsort(queue, queued, sizeof(uint32_t), compare_u32);

    size_t unique = 0U;

    for (size_t index = 0U; index < queued; ++index) {
        if (unique == 0U || queue[index] != queue[unique - 1U]) {
            queue[unique++] = queue[index];
        }
    }

    state->prebake_total = 0U;
    state->prebake_done = 0U;

    mano_font_bake_cache_t *cache = state->bake_cache;
    size_t applied = 0U;

    for (size_t index = 0U; index < unique; ++index) {
        const uint32_t codepoint = queue[index];

        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t') {
            continue;
        }

        for (size_t role = 0U;
             role < sizeof(BAKED_FACES) / sizeof(BAKED_FACES[0]); ++role) {
            const mano_font_face_t wanted = BAKED_FACES[role];

            const mano_font_face_t face =
                mano_text_rasterizer_canonical_face(state->rasterizer, wanted);

            const uint64_t key = mano_glyph_key(face, codepoint);

            if (face != wanted) {
                continue;
            }

            bool present = false;

            for (size_t at = 0U; at < state->glyph_count; ++at) {
                if (state->glyphs[at].key == key) {
                    present = true;
                    break;
                }
            }

            if (present) {
                continue;
            }

            if (!mano_font_bake_cache_finalized(cache)) {
                (void)mano_font_bake_cache_mark_wanted(cache, key);
            }

            // A cached glyph reaches the atlas synchronously during the
            // startup call, before anything is on screen, so the upload costs
            // no frame the player would otherwise watch.
            const mano_baked_glyph_t *stored = mano_baked_glyph_table_find(
                mano_font_bake_cache_entries(cache), key);

            if (stored != NULL) {
                (void)mano_glyph_cache_store_baked(state, stored, false);
                applied += 1U;
                continue;
            }

            mano_text_prebaker_request(state->prebaker, face, codepoint);
            state->prebake_total += 1U;
        }
    }

    free(queue);

    mano_font_bake_cache_set_ready(cache,
                                   mano_font_bake_cache_disk_hit(cache) &&
                                       !mano_font_bake_cache_dirty(cache) &&
                                       state->prebake_total == 0U &&
                                       applied > 0U && !state->atlas_full);

    mano_glyph_cache_settle(state);
}

void mano_text_engine_state_rebuild_atlas(mano_text_engine_state_t *state) {
    if (state == NULL || !state->atlas_full) {
        return;
    }

    uint64_t *hot = NULL;
    size_t hot_count = 0U;

    if (mano_glyph_cache_hottest(state, &hot, &hot_count) != MANO_OK) {
        return;
    }

    // Reopening at a frame boundary is what makes this safe: no geometry that
    // is about to be recorded still refers to the old pages.
    mano_text_atlas_reset(state->atlas);
    free(state->glyphs);
    state->glyphs = NULL;
    state->glyph_count = 0U;
    state->glyph_capacity = 0U;
    state->atlas_full = false;

    if (mano_text_atlas_page_count(state->atlas) != 0) {
        for (size_t index = 0U; index < hot_count; ++index) {
            const mano_font_face_t face =
                (mano_font_face_t)(uint8_t)(hot[index] >> 32U);

            const uint32_t codepoint = (uint32_t)hot[index];

            mano_text_prebaker_request(state->prebaker, face, codepoint);
            state->prebake_total += 1U;
        }
    }

    free(hot);
}
