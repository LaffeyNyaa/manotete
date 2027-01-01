#include "manotete/engine/ui/glyph_cache.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/font_bake_store.h"
#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_atlas.h"
#include "manotete/engine/ui/text_rasterizer.h"

static const size_t GLYPH_CACHE_LIMIT = 1536U;

static void release_glyph_entry(mano_glyph_cache_entry_t *entry) {
    entry->key = 0U;
    entry->used = 0U;
}

static mano_glyph_cache_entry_t *
find_glyph(const mano_text_engine_state_t *state, uint64_t key) {
    for (size_t index = 0U; index < state->glyph_count; ++index) {
        if (state->glyphs[index].key == key) {
            return &state->glyphs[index];
        }
    }

    return NULL;
}

static mano_glyph_cache_entry_t *claim_glyph(mano_text_engine_state_t *state,
                                             uint64_t key) {
    mano_glyph_cache_entry_t *found = find_glyph(state, key);

    if (found != NULL) {
        return found;
    }

    if (state->glyph_count >= state->glyph_capacity) {
        const size_t grown =
            state->glyph_capacity == 0U ? 256U : state->glyph_capacity * 2U;

        mano_glyph_cache_entry_t *block = (mano_glyph_cache_entry_t *)realloc(
            state->glyphs, grown * sizeof(mano_glyph_cache_entry_t));

        if (block == NULL) {
            return NULL;
        }

        state->glyphs = block;
        state->glyph_capacity = grown;
    }

    mano_glyph_cache_entry_t *slot = &state->glyphs[state->glyph_count++];
    slot->key = key;
    slot->used = 0U;
    slot->glyph = (mano_text_glyph_t){0};
    slot->glyph.page = -1;

    return slot;
}

static void erase_glyph_at(mano_text_engine_state_t *state, size_t index) {
    release_glyph_entry(&state->glyphs[index]);

    if (index + 1U < state->glyph_count) {
        state->glyphs[index] = state->glyphs[state->glyph_count - 1U];
    }

    state->glyph_count -= 1U;
}

static int compare_stamped_desc(const void *left, const void *right) {
    const uint64_t *a = (const uint64_t *)left;
    const uint64_t *b = (const uint64_t *)right;
    return a[1] > b[1] ? -1 : (a[1] < b[1] ? 1 : 0);
}

static int compare_stamp(const void *left, const void *right) {
    const uint64_t a = *(const uint64_t *)left;
    const uint64_t b = *(const uint64_t *)right;
    return a < b ? -1 : (a > b ? 1 : 0);
}

void mano_glyph_cache_stamp(mano_text_engine_state_t *state, uint64_t key) {
    if (state == NULL) {
        return;
    }

    mano_glyph_cache_entry_t *entry = claim_glyph(state, key);

    if (entry != NULL) {
        entry->used = ++state->glyph_clock;
    }
}

void mano_glyph_cache_prune(mano_text_engine_state_t *state) {
    if (state == NULL || !mano_font_bake_cache_finalized(state->bake_cache) ||
        state->glyph_count <= GLYPH_CACHE_LIMIT) {
        return;
    }

    const size_t excess = state->glyph_count - GLYPH_CACHE_LIMIT;

    uint64_t *stamps =
        (uint64_t *)malloc(state->glyph_count * sizeof(uint64_t));

    if (stamps == NULL) {
        return;
    }

    for (size_t index = 0U; index < state->glyph_count; ++index) {
        stamps[index] = state->glyphs[index].used;
    }

    qsort(stamps, state->glyph_count, sizeof(uint64_t), compare_stamp);
    const uint64_t threshold = stamps[excess - 1U];
    free(stamps);

    for (size_t index = state->glyph_count; index > 0U;) {
        --index;

        if (state->glyphs[index].used <= threshold) {
            erase_glyph_at(state, index);
        }
    }
}

mano_text_glyph_t *mano_glyph_cache_finish(mano_text_engine_state_t *state,
                                           uint64_t key,
                                           const mano_text_glyph_t *glyph,
                                           bool placeholder) {
    if (state == NULL || glyph == NULL) {
        return NULL;
    }

    mano_glyph_cache_entry_t *slot = NULL;

    if (placeholder) {
        slot = find_glyph(state, key);
    }

    if (slot == NULL) {
        slot = claim_glyph(state, key);
    }

    if (slot == NULL) {
        return NULL;
    }

    slot->glyph = *glyph;
    slot->used = ++state->glyph_clock;
    mano_glyph_cache_prune(state);

    // Pruning swaps the last entry into a removed slot, so re-find the key.
    mano_glyph_cache_entry_t *after = find_glyph(state, key);
    return after != NULL ? &after->glyph : NULL;
}

mano_status_t mano_glyph_cache_hottest(const mano_text_engine_state_t *state,
                                       uint64_t **out, size_t *count) {
    if (state == NULL || out == NULL || count == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;
    *count = 0U;

    uint64_t *pairs =
        (uint64_t *)malloc(state->glyph_count * 2U * sizeof(uint64_t));

    if (state->glyph_count != 0U && pairs == NULL) {
        return MANO_ERR_ALLOC;
    }

    size_t found = 0U;

    for (size_t index = 0U; index < state->glyph_count; ++index) {
        if (state->glyphs[index].glyph.visible) {
            pairs[found * 2U] = state->glyphs[index].key;
            pairs[(found * 2U) + 1U] = state->glyphs[index].used;
            found += 1U;
        }
    }

    if (found <= 1U) {
        uint64_t *keys = (uint64_t *)malloc(found * sizeof(uint64_t));

        if (found != 0U && keys == NULL) {
            free(pairs);
            return MANO_ERR_ALLOC;
        }

        for (size_t index = 0U; index < found; ++index) {
            keys[index] = pairs[index * 2U];
        }

        free(pairs);
        *out = keys;
        *count = found;

        return MANO_OK;
    }

    qsort(pairs, found, 2U * sizeof(uint64_t), compare_stamped_desc);

    const size_t keep = found - (found / 2U);
    uint64_t *keys = (uint64_t *)malloc(keep * sizeof(uint64_t));

    if (keys == NULL) {
        free(pairs);
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < keep; ++index) {
        keys[index] = pairs[index * 2U];
    }

    free(pairs);
    *out = keys;
    *count = keep;

    return MANO_OK;
}

void mano_glyph_cache_settle(mano_text_engine_state_t *state) {
    if (state == NULL || state->bake_cache == NULL) {
        return;
    }

    mano_font_bake_cache_t *cache = state->bake_cache;

    if (mano_font_bake_cache_finalized(cache) ||
        state->prebake_done < state->prebake_total) {
        return;
    }

    mano_font_bake_cache_set_finalized(cache, true);

    if (mano_font_bake_cache_dirty(cache)) {
        mano_font_bake_cache_save(cache);
    }

    mano_font_bake_cache_clear_wanted(cache);
    mano_font_bake_cache_clear_entries(cache);
}

static void keep_texels(mano_text_engine_state_t *state,
                        const mano_baked_glyph_t *baked, bool steal) {
    mano_font_bake_cache_t *cache = state->bake_cache;

    if (cache == NULL || mano_font_bake_cache_finalized(cache) ||
        !mano_font_bake_cache_wants(
            cache, mano_glyph_key(baked->face, baked->codepoint))) {
        return;
    }

    mano_baked_glyph_table_t *entries = mano_font_bake_cache_entries(cache);
    const uint64_t key = mano_glyph_key(baked->face, baked->codepoint);
    bool inserted = false;

    mano_baked_glyph_t *slot =
        mano_baked_glyph_table_claim(entries, key, &inserted);

    if (slot == NULL) {
        return;
    }

    if (inserted) {
        if (steal) {
            mano_baked_glyph_move((mano_baked_glyph_t *)baked, slot);
        } else {
            (void)mano_baked_glyph_copy(baked, slot);
        }

        mano_font_bake_cache_set_dirty(cache, true);
    }
}

mano_text_glyph_t *mano_glyph_cache_store_baked(mano_text_engine_state_t *state,
                                                const mano_baked_glyph_t *baked,
                                                bool steal) {
    if (state == NULL || baked == NULL) {
        return NULL;
    }

    const uint64_t key = mano_glyph_key(baked->face, baked->codepoint);
    mano_glyph_cache_stamp(state, key);
    mano_glyph_cache_entry_t *cached = find_glyph(state, key);

    // Every bake of a startup-set glyph keeps its texels, including one an
    // earlier dedup already packed: the save wants the whole set even when the
    // atlas deduplicates the work.
    if (cached != NULL && (cached->glyph.visible || !baked->visible)) {
        // A freshly stamped entry carries no metrics yet, so an invisible glyph
        // such as a space must still take the baked advance before it is used.
        if (!baked->visible && !cached->glyph.visible) {
            cached->glyph.advance = baked->advance;
        }

        keep_texels(state, baked, steal);
        return &cached->glyph;
    }

    mano_text_glyph_t glyph = {0};
    glyph.page = -1;
    glyph.advance = baked->advance;

    if (!baked->visible) {
        keep_texels(state, baked, steal);
        return mano_glyph_cache_finish(state, key, &glyph, cached != NULL);
    }

    const mano_texel_extent_t extent = {
        .width = baked->texel_width,
        .height = baked->texel_height,
    };

    if (!mano_text_atlas_holds(extent)) {
        keep_texels(state, baked, steal);
        return mano_glyph_cache_finish(state, key, &glyph, cached != NULL);
    }

    mano_atlas_slot_t slot;

    if (mano_text_atlas_reserve(state->atlas, extent, &slot) != MANO_OK) {
        // Only a glyph that could fit a fresh page is worth retrying; one
        // larger than a page would fail the same way on every rebuild.
        state->atlas_full = true;
        keep_texels(state, baked, steal);
        return mano_glyph_cache_finish(state, key, &glyph, cached != NULL);
    }

    mano_text_atlas_upload(state->atlas, slot, extent, baked->texels,
                           baked->texel_size);

    const float size = (float)MANO_TEXT_ATLAS_PAGE_SIZE;

    glyph.page = slot.page;
    glyph.u0 = (float)slot.x / size;
    glyph.v0 = (float)slot.y / size;
    glyph.u1 = (float)(slot.x + baked->texel_width) / size;
    glyph.v1 = (float)(slot.y + baked->texel_height) / size;
    glyph.width = baked->width;
    glyph.height = baked->height;
    glyph.bearing_x = baked->bearing_x;
    glyph.bearing_y = baked->bearing_y;
    glyph.visible = true;

    keep_texels(state, baked, steal);
    return mano_glyph_cache_finish(state, key, &glyph, cached != NULL);
}
