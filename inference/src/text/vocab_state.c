#include "manotete/inference/text/vocab_state.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/model/gguf_types.h"
#include "manotete/inference/text/tokenizer_state.h"

static const char KV_TOKENS[] = "tokenizer.ggml.tokens";
static const char KV_SCORES[] = "tokenizer.ggml.scores";
static const char KV_TOKEN_TYPE[] = "tokenizer.ggml.token_type";
static const char KV_MERGES[] = "tokenizer.ggml.merges";
static const uint32_t MERGE_OFFSET_INVALID = 0xFFFFFFFFU;

typedef struct {
    const char *text;
    size_t text_size;
    uint32_t id;
} token_entry_t;

typedef struct {
    const char *left;
    size_t left_size;
    const char *right;
    size_t right_size;
} merge_pair_t;

typedef struct {
    uint32_t id;
    uint32_t text_size;
} special_sort_entry_t;

static uint64_t table_capacity_for(uint64_t entries) {
    uint64_t capacity = 16U;

    if (entries > (uint64_t)(SIZE_MAX / 4U)) {
        return 0U;
    }

    while (capacity < entries * 2U) {
        capacity *= 2U;
    }

    return capacity;
}

static uint32_t token_type_to_attr(int32_t type) {
    switch (type) {
    case 1:
        return MANO_TEXT_TOKEN_ATTR_NORMAL;
    case 2:
        return MANO_TEXT_TOKEN_ATTR_UNKNOWN;
    case 3:
        return MANO_TEXT_TOKEN_ATTR_CONTROL;
    case 4:
        return MANO_TEXT_TOKEN_ATTR_USER_DEFINED;
    case 5:
        return MANO_TEXT_TOKEN_ATTR_UNUSED;
    case 6:
        return MANO_TEXT_TOKEN_ATTR_BYTE;
    default:
        return MANO_TEXT_TOKEN_ATTR_UNDEFINED;
    }
}

static uint32_t read_le_u32(const unsigned char *data) {
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8U) |
           ((uint32_t)data[2] << 16U) | ((uint32_t)data[3] << 24U);
}

static float read_le_f32(const unsigned char *data) {
    const uint32_t bits = read_le_u32(data);
    float value = 0.0F;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static int32_t read_le_i32(const unsigned char *data) {
    return (int32_t)read_le_u32(data);
}

static char *copy_token_text(const char *text, size_t size) {
    char *copy = (char *)malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return copy;
}

static size_t string_chain_count(const mano_gguf_value_t *first) {
    size_t count = 0U;

    for (const mano_gguf_value_t *node = first; node != NULL;
         node = node->elements) {
        count++;
    }

    return count;
}

static int special_compare(const void *lhs, const void *rhs) {
    const special_sort_entry_t *a = (const special_sort_entry_t *)lhs;
    const special_sort_entry_t *b = (const special_sort_entry_t *)rhs;

    if (a->text_size != b->text_size) {
        return a->text_size > b->text_size ? -1 : 1;
    }

    if (a->id != b->id) {
        return a->id < b->id ? -1 : 1;
    }

    return 0;
}

uint64_t mano_text_vocab_hash_bytes(const char *bytes, size_t size) {
    uint64_t hash = 14695981039346656037ULL;

    for (size_t i = 0U; i < size; ++i) {
        hash ^= (uint8_t)bytes[i];
        hash *= 1099511628211ULL;
    }

    return hash;
}

static void vocab_table_insert(mano_text_vocab_state_t *state,
                               const token_entry_t *entry) {
    const uint64_t mask = state->table_capacity - 1U;

    const uint64_t hash =
        mano_text_vocab_hash_bytes(entry->text, entry->text_size);

    uint64_t index = hash & mask;

    while (state->vocab_table[index].id != MANO_TEXT_TOKEN_ID_INVALID) {
        if (state->vocab_table[index].hash == hash) {
            const mano_text_token_data_t *token =
                &state->tokens[state->vocab_table[index].id];

            if (token->text_size == entry->text_size &&
                (entry->text_size == 0U ||
                 memcmp(token->text, entry->text, entry->text_size) == 0)) {
                state->vocab_table[index].id = entry->id;
                return;
            }
        }

        index = (index + 1U) & mask;
    }

    state->vocab_table[index].hash = hash;
    state->vocab_table[index].id = entry->id;
}

static bool vocab_table_find(const mano_text_vocab_state_t *state,
                             const char *text, size_t size, uint32_t *out_id) {
    if (state->table_capacity == 0U) {
        return false;
    }

    const uint64_t mask = state->table_capacity - 1U;
    const uint64_t hash = mano_text_vocab_hash_bytes(text, size);
    uint64_t index = hash & mask;

    while (state->vocab_table[index].id != MANO_TEXT_TOKEN_ID_INVALID) {
        if (state->vocab_table[index].hash == hash) {
            const mano_text_token_data_t *token =
                &state->tokens[state->vocab_table[index].id];

            if (token->text_size == size &&
                (size == 0U || memcmp(token->text, text, size) == 0)) {
                *out_id = state->vocab_table[index].id;
                return true;
            }
        }

        index = (index + 1U) & mask;
    }

    return false;
}

static mano_status_t merge_arena_append(mano_text_vocab_state_t *state,
                                        const merge_pair_t *pair,
                                        uint32_t *out_offset) {
    const size_t total = pair->left_size + 1U + pair->right_size + 1U;

    if (total < pair->left_size ||
        (uint64_t)state->merge_arena_size + (uint64_t)total >
            (uint64_t)UINT32_MAX) {
        return MANO_ERR_RANGE;
    }

    if (state->merge_arena_size + total > state->merge_arena_capacity) {
        size_t capacity = state->merge_arena_capacity == 0U
                              ? 64U
                              : state->merge_arena_capacity * 2U;

        while (capacity < state->merge_arena_size + total) {
            if (capacity > SIZE_MAX / 2U) {
                capacity = state->merge_arena_size + total;
                break;
            }

            capacity *= 2U;
        }

        char *arena = (char *)realloc(state->merge_arena, capacity);

        if (arena == NULL) {
            return MANO_ERR_ALLOC;
        }

        state->merge_arena = arena;
        state->merge_arena_capacity = capacity;
    }

    const uint32_t offset = (uint32_t)state->merge_arena_size;
    char *dst = state->merge_arena + state->merge_arena_size;

    if (pair->left_size != 0U) {
        memcpy(dst, pair->left, pair->left_size);
    }

    dst[pair->left_size] = '\0';

    if (pair->right_size != 0U) {
        memcpy(dst + pair->left_size + 1U, pair->right, pair->right_size);
    }

    dst[pair->left_size + 1U + pair->right_size] = '\0';
    state->merge_arena_size += total;
    *out_offset = offset;
    return MANO_OK;
}

static mano_status_t merge_table_insert(mano_text_vocab_state_t *state,
                                        const merge_pair_t *pair,
                                        int32_t rank) {
    uint32_t offset = MERGE_OFFSET_INVALID;

    if (merge_arena_append(state, pair, &offset) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    const size_t total = pair->left_size + 1U + pair->right_size;
    const uint64_t mask = state->merge_table_capacity - 1U;

    const uint64_t hash =
        mano_text_vocab_hash_bytes(state->merge_arena + offset, total);

    uint64_t index = hash & mask;

    while (state->merge_table[index].text_offset != MERGE_OFFSET_INVALID) {
        index = (index + 1U) & mask;
    }

    state->merge_table[index].hash = hash;
    state->merge_table[index].text_offset = offset;
    state->merge_table[index].rank = rank;
    return MANO_OK;
}

static mano_status_t load_tokens(mano_text_vocab_state_t *state,
                                 const mano_gguf_value_t *first,
                                 const unsigned char *scores,
                                 const unsigned char *types) {
    const uint64_t capacity = table_capacity_for((uint64_t)state->vocab_size);

    if (capacity == 0U ||
        capacity > SIZE_MAX / sizeof(mano_text_vocab_entry_t)) {
        return MANO_ERR_RANGE;
    }

    state->tokens = (mano_text_token_data_t *)calloc(
        state->vocab_size, sizeof(mano_text_token_data_t));

    state->vocab_table = (mano_text_vocab_entry_t *)malloc(
        (size_t)capacity * sizeof(mano_text_vocab_entry_t));

    state->table_capacity = (size_t)capacity;

    if ((state->vocab_size != 0U && state->tokens == NULL) ||
        state->vocab_table == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (size_t i = 0U; i < state->table_capacity; ++i) {
        state->vocab_table[i].hash = 0U;
        state->vocab_table[i].id = MANO_TEXT_TOKEN_ID_INVALID;
    }

    const mano_gguf_value_t *node = first;

    for (uint32_t i = 0U; i < state->vocab_size; ++i) {
        mano_text_token_data_t *token = &state->tokens[i];

        if (node == NULL) {
            return MANO_ERR_PARSE;
        }

        if (node->text_size == 0U) {
            const int written = snprintf(NULL, 0, "[EMPTY_%u]", i);

            if (written < 0) {
                return MANO_ERR_PARSE;
            }

            const size_t text_size = (size_t)written;
            token->text = (char *)malloc(text_size + 1U);

            if (token->text == NULL) {
                return MANO_ERR_ALLOC;
            }

            if (snprintf(token->text, text_size + 1U, "[EMPTY_%u]", i) < 0) {
                return MANO_ERR_PARSE;
            }

            token->text_size = text_size;
        } else {
            token->text = copy_token_text(node->text, node->text_size);

            if (token->text == NULL) {
                return MANO_ERR_ALLOC;
            }

            token->text_size = node->text_size;
        }

        token->score =
            scores != NULL ? read_le_f32(scores + (size_t)i * 4U) : 0.0F;

        token->attr =
            types != NULL
                ? token_type_to_attr(read_le_i32(types + (size_t)i * 4U))
                : MANO_TEXT_TOKEN_ATTR_NORMAL;

        const token_entry_t entry = {
            .text = token->text,
            .text_size = token->text_size,
            .id = i,
        };

        vocab_table_insert(state, &entry);
        node = node->elements;
    }

    return MANO_OK;
}

static mano_status_t load_merges(mano_text_vocab_state_t *state,
                                 const mano_gguf_value_t *first) {
    const size_t count = string_chain_count(first);
    const uint64_t capacity = table_capacity_for((uint64_t)count);

    if (capacity == 0U ||
        capacity > SIZE_MAX / sizeof(mano_text_merge_entry_t)) {
        return MANO_ERR_RANGE;
    }

    state->merge_table = (mano_text_merge_entry_t *)malloc(
        (size_t)capacity * sizeof(mano_text_merge_entry_t));

    if (state->merge_table == NULL) {
        return MANO_ERR_ALLOC;
    }

    state->merge_table_capacity = (size_t)capacity;

    for (size_t i = 0U; i < state->merge_table_capacity; ++i) {
        state->merge_table[i].hash = 0U;
        state->merge_table[i].text_offset = MERGE_OFFSET_INVALID;
        state->merge_table[i].rank = 0;
    }

    size_t rank = 0U;

    for (const mano_gguf_value_t *node = first; node != NULL;
         node = node->elements, ++rank) {
        if (node->text_size == 0U || node->text == NULL) {
            continue;
        }

        const char *separator = NULL;

        for (size_t j = 1U; j < node->text_size; ++j) {
            if (node->text[j] == ' ') {
                separator = node->text + j;
                break;
            }
        }

        if (separator == NULL) {
            continue;
        }

        const merge_pair_t pair = {
            .left = node->text,
            .left_size = (size_t)(separator - node->text),
            .right = separator + 1U,
            .right_size =
                node->text_size - (size_t)(separator - node->text) - 1U,
        };

        if (merge_table_insert(state, &pair, (int32_t)rank) != MANO_OK) {
            return MANO_ERR_ALLOC;
        }
    }

    return MANO_OK;
}

static mano_status_t collect_specials(mano_text_vocab_state_t *state) {
    special_sort_entry_t *entries = (special_sort_entry_t *)malloc(
        state->vocab_size * sizeof(special_sort_entry_t));

    if (state->vocab_size != 0U && entries == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (uint32_t i = 0U; i < state->vocab_size; ++i) {
        const uint32_t attr = state->tokens[i].attr;

        const uint32_t mask = MANO_TEXT_TOKEN_ATTR_CONTROL |
                              MANO_TEXT_TOKEN_ATTR_USER_DEFINED |
                              MANO_TEXT_TOKEN_ATTR_UNKNOWN;

        if ((attr & mask) != 0U) {
            entries[state->special_count].id = i;

            entries[state->special_count].text_size =
                (uint32_t)state->tokens[i].text_size;

            state->special_count++;
        }
    }

    if (state->special_count != 0U) {
        qsort(entries, state->special_count, sizeof(special_sort_entry_t),
              special_compare);

        state->special_ids =
            (uint32_t *)malloc(state->special_count * sizeof(uint32_t));

        if (state->special_ids == NULL) {
            free(entries);
            return MANO_ERR_ALLOC;
        }

        for (size_t i = 0U; i < state->special_count; ++i) {
            state->special_ids[i] = entries[i].id;
        }
    }

    free(entries);
    return MANO_OK;
}

mano_text_vocab_state_t *mano_text_vocab_state_create(const mano_gguf_t *gguf) {
    if (gguf == NULL) {
        return NULL;
    }

    const mano_gguf_value_t *token_first = NULL;

    if (mano_gguf_read_string_array(gguf, KV_TOKENS, sizeof KV_TOKENS - 1U,
                                    &token_first) != MANO_OK) {
        return NULL;
    }

    const size_t token_count = string_chain_count(token_first);

    if (token_count > (size_t)UINT32_MAX) {
        return NULL;
    }

    const mano_gguf_value_t *merge_first = NULL;

    if (mano_gguf_read_string_array(gguf, KV_MERGES, sizeof KV_MERGES - 1U,
                                    &merge_first) != MANO_OK) {
        return NULL;
    }

    const mano_gguf_value_t *scores_value =
        mano_gguf_value(gguf, KV_SCORES, sizeof KV_SCORES - 1U);

    const mano_gguf_value_t *types_value =
        mano_gguf_value(gguf, KV_TOKEN_TYPE, sizeof KV_TOKEN_TYPE - 1U);

    const unsigned char *scores = NULL;
    size_t scores_size = 0U;
    const unsigned char *types = NULL;
    size_t types_size = 0U;

    if (scores_value != NULL &&
        scores_value->element_type == MANO_GGUF_TYPE_FLOAT32) {
        if (mano_gguf_read_number_array(gguf, KV_SCORES, sizeof KV_SCORES - 1U,
                                        &scores, &scores_size) != MANO_OK ||
            scores_size / 4U < token_count) {
            return NULL;
        }
    } else {
        scores = NULL;
    }

    if (types_value != NULL &&
        types_value->element_type == MANO_GGUF_TYPE_INT32) {
        if (mano_gguf_read_number_array(gguf, KV_TOKEN_TYPE,
                                        sizeof KV_TOKEN_TYPE - 1U, &types,
                                        &types_size) != MANO_OK ||
            types_size / 4U < token_count) {
            return NULL;
        }
    } else {
        types = NULL;
    }

    mano_text_vocab_state_t *state =
        (mano_text_vocab_state_t *)calloc(1U, sizeof *state);

    if (state == NULL) {
        return NULL;
    }

    state->vocab_size = (uint32_t)token_count;

    if (load_tokens(state, token_first, scores, types) != MANO_OK ||
        load_merges(state, merge_first) != MANO_OK ||
        collect_specials(state) != MANO_OK) {
        mano_text_vocab_state_destroy(state);
        return NULL;
    }

    return state;
}

void mano_text_vocab_state_destroy(mano_text_vocab_state_t *state) {
    if (state == NULL) {
        return;
    }

    if (state->tokens != NULL) {
        for (uint32_t i = 0U; i < state->vocab_size; ++i) {
            free(state->tokens[i].text);
        }
    }

    free(state->tokens);
    free(state->vocab_table);
    free(state->merge_arena);
    free(state->merge_table);
    free(state->special_ids);
    free(state);
}

uint32_t mano_text_vocab_state_size(const mano_text_vocab_state_t *state) {
    return state == NULL ? 0U : state->vocab_size;
}

const char *mano_text_vocab_state_text(const mano_text_vocab_state_t *state,
                                       uint32_t id, size_t *out_size) {
    if (state == NULL || id >= state->vocab_size) {
        return NULL;
    }

    if (out_size != NULL) {
        *out_size = state->tokens[id].text_size;
    }

    return state->tokens[id].text;
}

bool mano_text_vocab_state_is_control(const mano_text_vocab_state_t *state,
                                      uint32_t id) {
    if (state == NULL || id >= state->vocab_size) {
        return false;
    }

    const uint32_t mask =
        MANO_TEXT_TOKEN_ATTR_CONTROL | MANO_TEXT_TOKEN_ATTR_UNKNOWN;

    return (state->tokens[id].attr & mask) != 0U;
}

size_t
mano_text_vocab_state_special_count(const mano_text_vocab_state_t *state) {
    return state == NULL ? 0U : state->special_count;
}

uint32_t mano_text_vocab_state_special_at(const mano_text_vocab_state_t *state,
                                          size_t index) {
    if (state == NULL || index >= state->special_count) {
        return MANO_TEXT_TOKEN_ID_INVALID;
    }

    return state->special_ids[index];
}

bool mano_text_vocab_find_merge(const mano_text_vocab_state_t *state,
                                const char *left, size_t left_size,
                                const char *right, size_t right_size,
                                int32_t *out_rank) {
    if (state == NULL || state->merge_table_capacity == 0U) {
        return false;
    }

    const size_t total = left_size + 1U + right_size;
    const size_t total_plus = total + 1U;

    if (total < left_size || total_plus < total) {
        return false;
    }

    char stack_key[512];
    char *key = stack_key;

    if (total_plus > sizeof stack_key) {
        key = (char *)malloc(total_plus);

        if (key == NULL) {
            return false;
        }
    }

    if (left_size != 0U) {
        memcpy(key, left, left_size);
    }

    key[left_size] = '\0';

    if (right_size != 0U) {
        memcpy(key + left_size + 1U, right, right_size);
    }

    key[total] = '\0';

    const uint64_t mask = state->merge_table_capacity - 1U;
    const uint64_t hash = mano_text_vocab_hash_bytes(key, total);
    uint64_t index = hash & mask;
    bool found = false;

    while (state->merge_table[index].text_offset != MERGE_OFFSET_INVALID) {
        const mano_text_merge_entry_t *slot = &state->merge_table[index];

        if (slot->hash == hash &&
            (size_t)slot->text_offset + total_plus <= state->merge_arena_size &&
            memcmp(state->merge_arena + slot->text_offset, key, total_plus) ==
                0) {
            *out_rank = slot->rank;
            found = true;
            break;
        }

        index = (index + 1U) & mask;
    }

    if (key != stack_key) {
        free(key);
    }

    return found;
}

bool mano_text_vocab_find_token(const mano_text_vocab_state_t *state,
                                const char *bytes, size_t size,
                                uint32_t *out_id) {
    if (state == NULL) {
        return false;
    }

    return vocab_table_find(state, bytes, size, out_id);
}
