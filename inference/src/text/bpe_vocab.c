#include "manotete/inference/text/bpe_vocab.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/inference/text/tokenizer_state.h"
#include "manotete/inference/text/vocab_state.h"
#include "manotete/inference/text/vocab_state_types.h"

typedef struct mano_text_symbol {
    uint64_t start;
    uint64_t end;
    int64_t prev;
    int64_t next;
} mano_text_symbol_t;

typedef struct mano_text_bigram {
    uint32_t left;
    uint32_t right;
    uint64_t start;
    uint64_t mid;
    uint64_t end;
    int32_t rank;
} mano_text_bigram_t;

typedef struct mano_text_encode_scratch {
    char *encoded;
    size_t encoded_length;
    uint64_t *symbol_offsets;
    mano_text_symbol_t *symbols;
    size_t symbol_count;
    mano_text_bigram_t *heap;
    size_t heap_count;
    size_t heap_capacity;
} mano_text_encode_scratch_t;

struct mano_text_bpe_vocab {
    mano_text_vocab_state_t *state;
};

static void scratch_clear(mano_text_encode_scratch_t *scratch) {
    free(scratch->encoded);
    free(scratch->symbol_offsets);
    free(scratch->symbols);
    free(scratch->heap);
    scratch->encoded = NULL;
    scratch->symbol_offsets = NULL;
    scratch->symbols = NULL;
    scratch->heap = NULL;
    scratch->encoded_length = 0U;
    scratch->symbol_count = 0U;
    scratch->heap_count = 0U;
    scratch->heap_capacity = 0U;
}

static mano_status_t scratch_init(mano_text_encode_scratch_t *scratch,
                                  uint64_t word_length) {
    if (word_length > SIZE_MAX / 2U - 2U) {
        return MANO_ERR_ALLOC;
    }

    const size_t encoded_capacity = (size_t)word_length * 2U + 2U;
    const size_t offset_capacity = (size_t)word_length + 1U;
    const size_t symbol_capacity = (size_t)word_length;
    const size_t heap_capacity = (size_t)word_length * 2U + 2U;

    if (heap_capacity > SIZE_MAX / sizeof(mano_text_bigram_t) ||
        offset_capacity > SIZE_MAX / sizeof(uint64_t) ||
        symbol_capacity > SIZE_MAX / sizeof(mano_text_symbol_t)) {
        return MANO_ERR_ALLOC;
    }

    scratch->encoded = (char *)malloc(encoded_capacity);

    scratch->symbol_offsets =
        (uint64_t *)malloc(offset_capacity * sizeof(uint64_t));

    scratch->symbols = (mano_text_symbol_t *)malloc(symbol_capacity *
                                                    sizeof(mano_text_symbol_t));

    scratch->heap = (mano_text_bigram_t *)malloc(heap_capacity *
                                                 sizeof(mano_text_bigram_t));

    if (scratch->encoded == NULL || scratch->symbol_offsets == NULL ||
        (symbol_capacity != 0U && scratch->symbols == NULL) ||
        scratch->heap == NULL) {
        scratch_clear(scratch);
        return MANO_ERR_ALLOC;
    }

    scratch->heap_capacity = heap_capacity;
    return MANO_OK;
}

static void build_symbols(mano_text_encode_scratch_t *scratch, const char *text,
                          uint64_t word_offset, uint64_t word_length) {
    for (uint64_t i = 0U; i < word_length; ++i) {
        scratch->symbol_offsets[i] = (uint64_t)scratch->encoded_length;

        const uint32_t cpt =
            mano_text_unicode_byte_to_cpt((uint8_t)text[word_offset + i]);

        scratch->encoded_length += mano_text_unicode_cpt_to_utf8(
            cpt, scratch->encoded + scratch->encoded_length);
    }

    scratch->symbol_offsets[word_length] = (uint64_t)scratch->encoded_length;

    for (uint64_t i = 0U; i < word_length; ++i) {
        mano_text_symbol_t *sym = &scratch->symbols[i];
        sym->start = scratch->symbol_offsets[i];
        sym->end = scratch->symbol_offsets[i + 1U];
        sym->prev = i == 0U ? -1 : (int64_t)(i - 1U);
        sym->next = i + 1U == word_length ? -1 : (int64_t)(i + 1U);
    }

    scratch->symbol_count = (size_t)word_length;
}

static bool heap_entry_better(const mano_text_bigram_t *a,
                              const mano_text_bigram_t *b) {
    return a->rank < b->rank || (a->rank == b->rank && a->left < b->left);
}

static bool heap_entry_before(const mano_text_bigram_t *a,
                              const mano_text_bigram_t *b) {
    return a->rank > b->rank || (a->rank == b->rank && a->left > b->left);
}

static mano_status_t heap_push(mano_text_encode_scratch_t *scratch,
                               const mano_text_bigram_t *item) {
    if (scratch->heap_count == scratch->heap_capacity) {
        if (scratch->heap_capacity > SIZE_MAX / 2U) {
            return MANO_ERR_ALLOC;
        }

        const size_t capacity = scratch->heap_capacity * 2U;

        mano_text_bigram_t *heap = (mano_text_bigram_t *)realloc(
            scratch->heap, capacity * sizeof(mano_text_bigram_t));

        if (heap == NULL) {
            return MANO_ERR_ALLOC;
        }

        scratch->heap = heap;
        scratch->heap_capacity = capacity;
    }

    size_t i = scratch->heap_count++;

    while (i > 0U) {
        const size_t parent = (i - 1U) / 2U;

        if (heap_entry_before(&scratch->heap[parent], item)) {
            scratch->heap[i] = scratch->heap[parent];
            i = parent;
        } else {
            break;
        }
    }

    scratch->heap[i] = *item;
    return MANO_OK;
}

static mano_text_bigram_t heap_pop(mano_text_encode_scratch_t *scratch) {
    const mano_text_bigram_t top = scratch->heap[0];
    scratch->heap[0] = scratch->heap[--scratch->heap_count];
    size_t i = 0U;

    for (;;) {
        const size_t left = (i * 2U) + 1U;
        const size_t right = (i * 2U) + 2U;
        size_t best = i;

        if (left < scratch->heap_count &&
            heap_entry_better(&scratch->heap[left], &scratch->heap[best])) {
            best = left;
        }

        if (right < scratch->heap_count &&
            heap_entry_better(&scratch->heap[right], &scratch->heap[best])) {
            best = right;
        }

        if (best == i) {
            break;
        }

        const mano_text_bigram_t swap = scratch->heap[i];
        scratch->heap[i] = scratch->heap[best];
        scratch->heap[best] = swap;
        i = best;
    }

    return top;
}

static mano_status_t push_merge(mano_text_encode_scratch_t *scratch,
                                const mano_text_vocab_state_t *state,
                                uint32_t left, uint32_t right) {
    const mano_text_symbol_t *a = &scratch->symbols[left];
    const mano_text_symbol_t *b = &scratch->symbols[right];
    int32_t rank = 0;

    if (!mano_text_vocab_find_merge(
            state, scratch->encoded + a->start, (size_t)(a->end - a->start),
            scratch->encoded + b->start, (size_t)(b->end - b->start), &rank)) {
        return MANO_OK;
    }

    const mano_text_bigram_t item = {
        .left = left,
        .right = right,
        .start = a->start,
        .mid = b->start,
        .end = b->end,
        .rank = rank,
    };

    return heap_push(scratch, &item);
}

static mano_status_t apply_merges(mano_text_encode_scratch_t *scratch,
                                  const mano_text_vocab_state_t *state) {
    mano_status_t status = MANO_OK;

    while (scratch->heap_count != 0U && status == MANO_OK) {
        const mano_text_bigram_t pair = heap_pop(scratch);
        mano_text_symbol_t *left = &scratch->symbols[pair.left];
        mano_text_symbol_t *right = &scratch->symbols[pair.right];

        if (left->end != pair.mid || right->end != pair.end) {
            continue;
        }

        left->end = right->end;
        right->end = right->start;
        left->next = right->next;

        if (right->next >= 0) {
            scratch->symbols[right->next].prev = (int64_t)pair.left;
        }

        if (left->prev >= 0) {
            status =
                push_merge(scratch, state, (uint32_t)left->prev, pair.left);
        }

        if (status == MANO_OK && left->next >= 0) {
            status =
                push_merge(scratch, state, pair.left, (uint32_t)left->next);
        }
    }

    return status;
}

static mano_status_t emit_tokens(mano_text_encode_scratch_t *scratch,
                                 const mano_text_vocab_state_t *state,
                                 mano_text_id_list_t *out) {
    for (size_t i = 0U; i < scratch->symbol_count; ++i) {
        const mano_text_symbol_t *sym = &scratch->symbols[i];

        if (sym->end == sym->start) {
            continue;
        }

        uint32_t id = 0U;

        if (mano_text_vocab_find_token(state, scratch->encoded + sym->start,
                                       (size_t)(sym->end - sym->start), &id)) {
            const mano_status_t status = mano_text_id_list_push(out, id);

            if (status != MANO_OK) {
                return status;
            }

            continue;
        }

        for (uint64_t j = sym->start; j < sym->end; ++j) {
            if (mano_text_vocab_find_token(state, scratch->encoded + j, 1U,
                                           &id)) {
                const mano_status_t status = mano_text_id_list_push(out, id);

                if (status != MANO_OK) {
                    return status;
                }
            }
        }
    }

    return MANO_OK;
}

mano_text_bpe_vocab_t *mano_text_bpe_vocab_create(const mano_gguf_t *gguf) {
    mano_text_vocab_state_t *state = mano_text_vocab_state_create(gguf);

    if (state == NULL) {
        return NULL;
    }

    mano_text_bpe_vocab_t *vocab =
        (mano_text_bpe_vocab_t *)malloc(sizeof *vocab);

    if (vocab == NULL) {
        mano_text_vocab_state_destroy(state);
        return NULL;
    }

    vocab->state = state;
    return vocab;
}

void mano_text_bpe_vocab_destroy(mano_text_bpe_vocab_t *vocab) {
    if (vocab == NULL) {
        return;
    }

    mano_text_vocab_state_destroy(vocab->state);
    free(vocab);
}

uint32_t mano_text_bpe_vocab_size(const mano_text_bpe_vocab_t *vocab) {
    return mano_text_vocab_state_size(vocab == NULL ? NULL : vocab->state);
}

const char *mano_text_bpe_vocab_text(const mano_text_bpe_vocab_t *vocab,
                                     uint32_t id, size_t *out_size) {
    return mano_text_vocab_state_text(vocab == NULL ? NULL : vocab->state, id,
                                      out_size);
}

bool mano_text_bpe_vocab_is_control(const mano_text_bpe_vocab_t *vocab,
                                    uint32_t id) {
    return mano_text_vocab_state_is_control(vocab == NULL ? NULL : vocab->state,
                                            id);
}

size_t mano_text_bpe_vocab_special_count(const mano_text_bpe_vocab_t *vocab) {
    return mano_text_vocab_state_special_count(vocab == NULL ? NULL
                                                             : vocab->state);
}

uint32_t mano_text_bpe_vocab_special_at(const mano_text_bpe_vocab_t *vocab,
                                        size_t index) {
    return mano_text_vocab_state_special_at(vocab == NULL ? NULL : vocab->state,
                                            index);
}

mano_status_t mano_text_bpe_vocab_encode_word(
    const mano_text_bpe_vocab_t *vocab, const char *text, size_t text_size,
    mano_text_window_t word, mano_text_id_list_t *out) {
    if (vocab == NULL || out == NULL || (text == NULL && text_size != 0U) ||
        word.offset > text_size || word.length > text_size - word.offset) {
        return MANO_ERR_INVALID;
    }

    if (word.length == 0U) {
        return MANO_OK;
    }

    mano_text_encode_scratch_t scratch = {0};
    mano_status_t status = scratch_init(&scratch, word.length);

    if (status != MANO_OK) {
        return status;
    }

    build_symbols(&scratch, text, word.offset, word.length);

    for (size_t i = 1U; i < scratch.symbol_count && status == MANO_OK; ++i) {
        status =
            push_merge(&scratch, vocab->state, (uint32_t)(i - 1U), (uint32_t)i);
    }

    if (status == MANO_OK) {
        status = apply_merges(&scratch, vocab->state);
    }

    if (status == MANO_OK) {
        status = emit_tokens(&scratch, vocab->state, out);
    }

    scratch_clear(&scratch);
    return status;
}

mano_status_t
mano_text_bpe_vocab_append_piece(const mano_text_bpe_vocab_t *vocab,
                                 uint32_t id, bool special,
                                 mano_text_byte_list_t *out) {
    return mano_text_vocab_state_append_piece(
        vocab == NULL ? NULL : vocab->state, id, special, out);
}
