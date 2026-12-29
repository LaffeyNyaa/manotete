#include "manotete/engine/ui/text_rasterizer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <freetype/freetype.h>
#include <ft2build.h>

#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/sdf_field.h"

static const uint32_t MANO_MISSING_CODEPOINT = 0x003FU;
static const float MANO_MISSING_ADVANCE = 0.5F;

typedef struct mano_face_slot {
    FT_Face face;
    float ascent;
    float descent;
} mano_face_slot_t;

struct mano_text_rasterizer {
    FT_Library library;
    const mano_font_set_t *fonts;

    // One slot per distinct font blob; the set names at most three blobs.
    mano_face_slot_t slots[3];
    const mano_font_blob_t *opened[3];
    size_t slot_count;

    bool has_body;
    bool has_title;
    bool has_fallback;
    size_t body;
    size_t title;
    size_t fallback;
};

static bool open_face(mano_text_rasterizer_t *state,
                      const mano_font_blob_t *blob, size_t *out_index) {
    if (blob == NULL || blob->bytes == NULL || blob->size == 0U ||
        state->library == NULL) {
        return false;
    }

    for (size_t index = 0; index < state->slot_count; ++index) {
        if (state->opened[index] == blob) {
            *out_index = index;
            return true;
        }
    }

    if (state->slot_count >= 3U) {
        return false;
    }

    FT_Face face = NULL;

    const FT_Error error = FT_New_Memory_Face(state->library, blob->bytes,
                                              (FT_Long)blob->size, 0, &face);

    if (error != 0 || face == NULL) {
        return false;
    }

    FT_Set_Pixel_Sizes(face, 0, (FT_UInt)MANO_BAKE_PIXELS_PER_EM);

    const float unit = (float)MANO_BAKE_PIXELS_PER_EM;
    mano_face_slot_t *slot = &state->slots[state->slot_count];

    slot->face = face;
    slot->ascent = (float)face->size->metrics.ascender / 64.0F / unit;
    slot->descent = -(float)face->size->metrics.descender / 64.0F / unit;

    state->opened[state->slot_count] = blob;
    *out_index = state->slot_count;
    state->slot_count += 1U;
    return true;
}

static bool slot_for(const mano_text_rasterizer_t *state, mano_font_face_t face,
                     size_t *out_index) {
    if (face == MANO_FONT_FACE_TITLE && state->has_title) {
        *out_index = state->title;
        return true;
    }

    if (!state->has_body) {
        return false;
    }

    *out_index = state->body;
    return true;
}

typedef struct mano_face_glyph {
    FT_Face face;
    FT_UInt index;
} mano_face_glyph_t;

static bool resolve_glyph(const mano_text_rasterizer_t *state,
                          mano_font_face_t face, uint32_t codepoint,
                          mano_face_glyph_t *out) {
    size_t selected = 0;

    if (!slot_for(state, face, &selected)) {
        return false;
    }

    out->face = state->slots[selected].face;
    out->index = FT_Get_Char_Index(out->face, codepoint);

    if (out->index == 0U && state->has_fallback &&
        state->fallback != selected) {
        const FT_UInt found =
            FT_Get_Char_Index(state->slots[state->fallback].face, codepoint);

        if (found != 0U) {
            out->face = state->slots[state->fallback].face;
            out->index = found;
        }
    }

    return true;
}

mano_status_t mano_text_rasterizer_create(const mano_font_set_t *fonts,
                                          mano_text_rasterizer_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    if (fonts == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_text_rasterizer_t *state =
        (mano_text_rasterizer_t *)calloc(1U, sizeof(mano_text_rasterizer_t));

    if (state == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (FT_Init_FreeType(&state->library) != 0) {
        free(state);
        return MANO_ERR_STATE;
    }

    state->fonts = fonts;
    state->has_body = open_face(state, fonts->body, &state->body);
    state->has_title = open_face(state, fonts->title, &state->title);
    state->has_fallback = open_face(state, fonts->fallback, &state->fallback);

    if (!state->has_body) {
        mano_text_rasterizer_destroy(state);
        return MANO_ERR_INVALID;
    }

    *out = state;
    return MANO_OK;
}

void mano_text_rasterizer_destroy(mano_text_rasterizer_t *rasterizer) {
    if (rasterizer == NULL) {
        return;
    }

    for (size_t index = 0; index < rasterizer->slot_count; ++index) {
        if (rasterizer->slots[index].face != NULL) {
            FT_Done_Face(rasterizer->slots[index].face);
        }
    }

    if (rasterizer->library != NULL) {
        FT_Done_FreeType(rasterizer->library);
    }

    free(rasterizer);
}

float mano_text_rasterizer_ascent_em(const mano_text_rasterizer_t *rasterizer,
                                     mano_font_face_t face) {
    if (rasterizer == NULL) {
        return 0.0F;
    }

    size_t selected = 0;

    return slot_for(rasterizer, face, &selected)
               ? rasterizer->slots[selected].ascent
               : 0.0F;
}

float mano_text_rasterizer_descent_em(const mano_text_rasterizer_t *rasterizer,
                                      mano_font_face_t face) {
    if (rasterizer == NULL) {
        return 0.0F;
    }

    size_t selected = 0;

    return slot_for(rasterizer, face, &selected)
               ? rasterizer->slots[selected].descent
               : 0.0F;
}

mano_font_face_t
mano_text_rasterizer_canonical_face(const mano_text_rasterizer_t *rasterizer,
                                    mano_font_face_t face) {
    if (face != MANO_FONT_FACE_TITLE) {
        return MANO_FONT_FACE_BODY;
    }

    if (rasterizer == NULL || !rasterizer->has_title ||
        rasterizer->title == rasterizer->body) {
        return MANO_FONT_FACE_BODY;
    }

    return MANO_FONT_FACE_TITLE;
}

bool mano_text_rasterizer_bake(mano_text_rasterizer_t *rasterizer,
                               mano_font_face_t face, uint32_t codepoint,
                               mano_baked_glyph_t *out) {
    if (rasterizer == NULL || out == NULL) {
        return false;
    }

    mano_baked_glyph_release(out);
    out->face = face;
    out->codepoint = codepoint;

    mano_face_glyph_t resolved;

    if (!resolve_glyph(rasterizer, face, codepoint, &resolved)) {
        return false;
    }

    if (resolved.index == 0U) {
        if (codepoint == MANO_MISSING_CODEPOINT) {
            out->advance = MANO_MISSING_ADVANCE;
            return true;
        }

        mano_baked_glyph_t substitute;

        mano_baked_glyph_init(&substitute);

        if (!mano_text_rasterizer_bake(rasterizer, face, MANO_MISSING_CODEPOINT,
                                       &substitute)) {
            return false;
        }

        mano_baked_glyph_move(&substitute, out);
        out->face = face;
        out->codepoint = codepoint;
        return true;
    }

    if (FT_Load_Glyph(resolved.face, resolved.index,
                      FT_LOAD_RENDER | FT_LOAD_NO_HINTING) != 0) {
        out->advance = MANO_MISSING_ADVANCE;
        return true;
    }

    const FT_GlyphSlot slot = resolved.face->glyph;
    const float unit = (float)MANO_BAKE_PIXELS_PER_EM;

    out->advance = (float)slot->advance.x / 64.0F / unit;

    const FT_Bitmap *bitmap = &slot->bitmap;

    if (bitmap->width == 0U || bitmap->rows == 0U || bitmap->buffer == NULL) {
        return true;
    }

    const int width = (int)bitmap->width;
    const int height = (int)bitmap->rows;
    const int spread = MANO_SPREAD_TEXELS;
    const int padded_width = width + (spread * 2);
    const int padded_height = height + (spread * 2);
    const size_t coverage_size = (size_t)padded_width * (size_t)padded_height;
    uint8_t *coverage = (uint8_t *)calloc(coverage_size, 1U);

    if (coverage == NULL) {
        return false;
    }

    const int pitch = bitmap->pitch;
    const size_t stride = (size_t)(pitch >= 0 ? pitch : -pitch);

    for (int row = 0; row < height; ++row) {
        const size_t source_row = (size_t)(pitch >= 0 ? row : height - 1 - row);
        const uint8_t *source = bitmap->buffer + (source_row * stride);

        uint8_t *target = coverage +
                          ((size_t)(row + spread) * (size_t)padded_width) +
                          (size_t)spread;

        memcpy(target, source, (size_t)width);
    }

    mano_distance_field_t field;

    mano_distance_field_init(&field);

    const mano_pixel_extent_t extent = {padded_width, padded_height};

    const mano_status_t status = mano_build_distance_field(
        coverage, coverage_size, extent, spread, &field);

    free(coverage);

    if (status != MANO_OK) {
        out->advance = MANO_MISSING_ADVANCE;
        return false;
    }

    out->texel_width = padded_width;
    out->texel_height = padded_height;
    out->texel_size = (size_t)padded_width * (size_t)padded_height;
    out->width = (float)padded_width / unit;
    out->height = (float)padded_height / unit;
    out->bearing_x = (float)(slot->bitmap_left - spread) / unit;
    out->bearing_y = (float)(slot->bitmap_top + spread) / unit;
    out->texels = field.texels;
    out->visible = true;
    return true;
}

float mano_text_rasterizer_advance_em(mano_text_rasterizer_t *rasterizer,
                                      mano_font_face_t face,
                                      uint32_t codepoint) {
    if (rasterizer == NULL) {
        return MANO_MISSING_ADVANCE;
    }

    mano_face_glyph_t resolved;

    if (!resolve_glyph(rasterizer, face, codepoint, &resolved)) {
        return MANO_MISSING_ADVANCE;
    }

    if (resolved.index == 0U) {
        if (codepoint == MANO_MISSING_CODEPOINT) {
            return MANO_MISSING_ADVANCE;
        }

        return mano_text_rasterizer_advance_em(rasterizer, face,
                                               MANO_MISSING_CODEPOINT);
    }

    if (FT_Load_Glyph(resolved.face, resolved.index, FT_LOAD_NO_HINTING) != 0) {
        return MANO_MISSING_ADVANCE;
    }

    return (float)resolved.face->glyph->advance.x / 64.0F /
           (float)MANO_BAKE_PIXELS_PER_EM;
}

void mano_baked_glyph_init(mano_baked_glyph_t *glyph) {
    if (glyph == NULL) {
        return;
    }

    memset(glyph, 0, sizeof(*glyph));
}

void mano_baked_glyph_release(mano_baked_glyph_t *glyph) {
    if (glyph == NULL) {
        return;
    }

    free(glyph->texels);
    mano_baked_glyph_init(glyph);
}

mano_status_t mano_baked_glyph_copy(const mano_baked_glyph_t *source,
                                    mano_baked_glyph_t *destination) {
    if (source == NULL || destination == NULL) {
        return MANO_ERR_INVALID;
    }

    if (source == destination) {
        return MANO_OK;
    }

    uint8_t *copy = NULL;

    if (source->texels != NULL && source->texel_size > 0U) {
        copy = (uint8_t *)malloc(source->texel_size);

        if (copy == NULL) {
            return MANO_ERR_ALLOC;
        }

        memcpy(copy, source->texels, source->texel_size);
    }

    mano_baked_glyph_release(destination);
    *destination = *source;
    destination->texels = copy;
    return MANO_OK;
}

void mano_baked_glyph_move(mano_baked_glyph_t *source,
                           mano_baked_glyph_t *destination) {
    if (source == NULL || destination == NULL || source == destination) {
        return;
    }

    mano_baked_glyph_release(destination);
    *destination = *source;
    mano_baked_glyph_init(source);
}

static size_t table_slot_for(uint64_t key, size_t capacity) {
    uint64_t mixed = key;

    mixed ^= mixed >> 33U;
    mixed *= 0xFF51AFD7ED558CCDULL;
    mixed ^= mixed >> 33U;
    return (size_t)(mixed & (uint64_t)(capacity - 1U));
}

static bool table_grow(mano_baked_glyph_table_t *table, size_t wanted) {
    size_t capacity = 16U;

    while (capacity < wanted) {
        capacity *= 2U;
    }

    mano_baked_glyph_entry_t *items = (mano_baked_glyph_entry_t *)calloc(
        capacity, sizeof(mano_baked_glyph_entry_t));

    if (items == NULL) {
        return false;
    }

    for (size_t index = 0; index < table->capacity; ++index) {
        mano_baked_glyph_entry_t *old = &table->items[index];

        if (old->state != MANO_BAKED_GLYPH_SLOT_FILLED) {
            continue;
        }

        size_t target = table_slot_for(old->key, capacity);

        while (items[target].state == MANO_BAKED_GLYPH_SLOT_FILLED) {
            target = (target + 1U) & (capacity - 1U);
        }

        items[target].key = old->key;
        items[target].state = MANO_BAKED_GLYPH_SLOT_FILLED;
        items[target].glyph = old->glyph;
    }

    free(table->items);
    table->items = items;
    table->capacity = capacity;
    return true;
}

void mano_baked_glyph_table_init(mano_baked_glyph_table_t *table) {
    if (table == NULL) {
        return;
    }

    table->items = NULL;
    table->capacity = 0U;
    table->count = 0U;
}

void mano_baked_glyph_table_release(mano_baked_glyph_table_t *table) {
    if (table == NULL) {
        return;
    }

    mano_baked_glyph_table_clear(table);
    free(table->items);
    mano_baked_glyph_table_init(table);
}

void mano_baked_glyph_table_clear(mano_baked_glyph_table_t *table) {
    if (table == NULL) {
        return;
    }

    for (size_t index = 0; index < table->capacity; ++index) {
        mano_baked_glyph_entry_t *entry = &table->items[index];

        if (entry->state == MANO_BAKED_GLYPH_SLOT_FILLED) {
            mano_baked_glyph_release(&entry->glyph);
        }

        entry->state = MANO_BAKED_GLYPH_SLOT_EMPTY;
        entry->key = 0U;
    }

    table->count = 0U;
}

mano_baked_glyph_t *mano_baked_glyph_table_find(mano_baked_glyph_table_t *table,
                                                uint64_t key) {
    if (table == NULL || table->capacity == 0U || table->count == 0U) {
        return NULL;
    }

    size_t index = table_slot_for(key, table->capacity);

    for (size_t probe = 0; probe < table->capacity; ++probe) {
        mano_baked_glyph_entry_t *entry = &table->items[index];

        if (entry->state == MANO_BAKED_GLYPH_SLOT_EMPTY) {
            return NULL;
        }

        if (entry->state == MANO_BAKED_GLYPH_SLOT_FILLED && entry->key == key) {
            return &entry->glyph;
        }

        index = (index + 1U) & (table->capacity - 1U);
    }

    return NULL;
}

mano_baked_glyph_t *
mano_baked_glyph_table_claim(mano_baked_glyph_table_t *table, uint64_t key,
                             bool *inserted) {
    if (inserted != NULL) {
        *inserted = false;
    }

    if (table == NULL) {
        return NULL;
    }

    if (table->capacity == 0U ||
        (table->count + 1U) * 4U >= table->capacity * 3U) {
        const size_t wanted =
            table->capacity == 0U ? 16U : table->capacity * 2U;

        if (!table_grow(table, wanted)) {
            return NULL;
        }
    }

    size_t index = table_slot_for(key, table->capacity);
    size_t first_tombstone = table->capacity;

    for (size_t probe = 0; probe < table->capacity; ++probe) {
        mano_baked_glyph_entry_t *entry = &table->items[index];

        if (entry->state == MANO_BAKED_GLYPH_SLOT_FILLED) {
            if (entry->key == key) {
                return &entry->glyph;
            }
        } else if (entry->state == MANO_BAKED_GLYPH_SLOT_TOMBSTONE) {
            if (first_tombstone == table->capacity) {
                first_tombstone = index;
            }
        } else {
            const size_t target =
                first_tombstone != table->capacity ? first_tombstone : index;

            mano_baked_glyph_entry_t *slot = &table->items[target];

            slot->key = key;
            slot->state = MANO_BAKED_GLYPH_SLOT_FILLED;
            mano_baked_glyph_init(&slot->glyph);
            table->count += 1U;

            if (inserted != NULL) {
                *inserted = true;
            }

            return &slot->glyph;
        }

        index = (index + 1U) & (table->capacity - 1U);
    }

    return NULL;
}

void mano_baked_glyph_table_erase(mano_baked_glyph_table_t *table,
                                  uint64_t key) {
    if (table == NULL || table->capacity == 0U || table->count == 0U) {
        return;
    }

    size_t index = table_slot_for(key, table->capacity);

    for (size_t probe = 0; probe < table->capacity; ++probe) {
        mano_baked_glyph_entry_t *entry = &table->items[index];

        if (entry->state == MANO_BAKED_GLYPH_SLOT_EMPTY) {
            return;
        }

        if (entry->state == MANO_BAKED_GLYPH_SLOT_FILLED && entry->key == key) {
            mano_baked_glyph_release(&entry->glyph);
            entry->state = MANO_BAKED_GLYPH_SLOT_TOMBSTONE;
            table->count -= 1U;
            return;
        }

        index = (index + 1U) & (table->capacity - 1U);
    }
}

const mano_baked_glyph_entry_t *
mano_baked_glyph_table_at(const mano_baked_glyph_table_t *table, size_t index) {
    if (table == NULL || index >= table->capacity) {
        return NULL;
    }

    return &table->items[index];
}

size_t mano_baked_glyph_table_capacity(const mano_baked_glyph_table_t *table) {
    return table == NULL ? 0U : table->capacity;
}
