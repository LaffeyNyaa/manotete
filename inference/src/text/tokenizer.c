#include "manotete/inference/text/tokenizer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/text/bpe_vocab.h"
#include "manotete/inference/text/pretokenizer.h"
#include "manotete/inference/text/text_window.h"
#include "manotete/inference/text/tokenizer_state.h"
#include "manotete/inference/text/vocab_state.h"

static const char KV_MODEL[] = "tokenizer.ggml.model";
static const char KV_PRE[] = "tokenizer.ggml.pre";
static const char KV_BOS_ID[] = "tokenizer.ggml.bos_token_id";
static const char KV_EOS_ID[] = "tokenizer.ggml.eos_token_id";
static const char KV_ADD_BOS[] = "tokenizer.ggml.add_bos_token";
static const char KV_ADD_EOS[] = "tokenizer.ggml.add_eos_token";
static const uint64_t MAX_TEXT_SIZE = 0x7FFFFFFULL;

typedef struct mano_text_fragment {
    bool is_token;
    uint32_t id;
    uint64_t offset;
    uint64_t length;
} mano_text_fragment_t;

typedef struct mano_text_fragment_list {
    mano_text_fragment_t *items;
    size_t count;
    size_t capacity;
} mano_text_fragment_list_t;

struct mano_text_tokenizer {
    mano_text_bpe_vocab_t *vocab;
    int64_t bos_id_value;
    int64_t eos_id_value;
    bool add_bos_value;
    bool add_eos_value;
    mano_text_pre_t pre;
};

static void fragment_list_clear(mano_text_fragment_list_t *list) {
    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static mano_status_t fragment_list_push(mano_text_fragment_list_t *list,
                                        const mano_text_fragment_t *fragment) {
    if (list->count == list->capacity) {
        const size_t capacity = list->capacity == 0U ? 8U : list->capacity * 2U;

        if (capacity < list->capacity ||
            capacity > SIZE_MAX / sizeof(mano_text_fragment_t)) {
            return MANO_ERR_ALLOC;
        }

        mano_text_fragment_t *items = (mano_text_fragment_t *)realloc(
            list->items, capacity * sizeof(mano_text_fragment_t));

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->items = items;
        list->capacity = capacity;
    }

    list->items[list->count++] = *fragment;
    return MANO_OK;
}

static size_t find_substring(const char *haystack, size_t haystack_size,
                             const char *needle, size_t needle_size) {
    if (needle_size == 0U || needle_size > haystack_size) {
        return SIZE_MAX;
    }

    for (size_t i = 0U; i <= haystack_size - needle_size; ++i) {
        if (memcmp(haystack + i, needle, needle_size) == 0) {
            return i;
        }
    }

    return SIZE_MAX;
}

static mano_status_t cut_special(const char *text, const char *special,
                                 size_t special_size, uint32_t special_id,
                                 const mano_text_fragment_list_t *fragments,
                                 mano_text_fragment_list_t *next) {
    // An empty special matched nowhere for the old scan, so it must not match
    // every position here either.
    for (size_t f = 0U; f < fragments->count; ++f) {
        const mano_text_fragment_t *fragment = &fragments->items[f];

        if (fragment->is_token) {
            const mano_status_t status = fragment_list_push(next, fragment);

            if (status != MANO_OK) {
                return status;
            }

            continue;
        }

        uint64_t base = fragment->offset;
        const uint64_t end = fragment->offset + fragment->length;

        for (;;) {
            const size_t found = find_substring(
                text + base, (size_t)(end - base), special, special_size);

            if (found == SIZE_MAX) {
                if (end > base) {
                    const mano_text_fragment_t tail = {
                        .is_token = false,
                        .id = 0U,
                        .offset = base,
                        .length = end - base,
                    };

                    const mano_status_t status =
                        fragment_list_push(next, &tail);

                    if (status != MANO_OK) {
                        return status;
                    }
                }

                break;
            }

            const uint64_t match = base + (uint64_t)found;

            if (match > base) {
                const mano_text_fragment_t head = {
                    .is_token = false,
                    .id = 0U,
                    .offset = base,
                    .length = match - base,
                };

                const mano_status_t status = fragment_list_push(next, &head);

                if (status != MANO_OK) {
                    return status;
                }
            }

            const mano_text_fragment_t token = {
                .is_token = true,
                .id = special_id,
                .offset = 0U,
                .length = 0U,
            };

            const mano_status_t status = fragment_list_push(next, &token);

            if (status != MANO_OK) {
                return status;
            }

            base = match + (uint64_t)special_size;
        }
    }

    return MANO_OK;
}

static mano_status_t partition_specials(const mano_text_bpe_vocab_t *vocab,
                                        const char *text, bool parse_special,
                                        mano_text_fragment_list_t *fragments) {
    const size_t special_count = mano_text_bpe_vocab_special_count(vocab);

    for (size_t i = 0U; i < special_count; ++i) {
        const uint32_t special_id = mano_text_bpe_vocab_special_at(vocab, i);

        if (!parse_special &&
            mano_text_bpe_vocab_is_control(vocab, special_id)) {
            continue;
        }

        size_t special_size = 0U;

        const char *special =
            mano_text_bpe_vocab_text(vocab, special_id, &special_size);

        if (special == NULL) {
            continue;
        }

        mano_text_fragment_list_t next = {0};

        const mano_status_t status = cut_special(text, special, special_size,
                                                 special_id, fragments, &next);

        fragment_list_clear(fragments);
        *fragments = next;

        if (status != MANO_OK) {
            fragment_list_clear(fragments);
            return status;
        }
    }

    return MANO_OK;
}

mano_text_tokenizer_t *mano_text_tokenizer_create(const char *path) {
    if (path == NULL) {
        return NULL;
    }

    mano_gguf_t *gguf = mano_gguf_create(path);

    if (gguf == NULL) {
        return NULL;
    }

    const char *model = NULL;
    const char *pre_name = NULL;
    mano_text_bpe_vocab_t *vocab = NULL;
    mano_text_tokenizer_t *tokenizer = NULL;

    if (mano_gguf_read_text(gguf, KV_MODEL, sizeof KV_MODEL - 1U, &model) !=
            MANO_OK ||
        model == NULL || strcmp(model, "gpt2") != 0) {
        goto done;
    }

    if (mano_gguf_read_text(gguf, KV_PRE, sizeof KV_PRE - 1U, &pre_name) !=
            MANO_OK ||
        pre_name == NULL) {
        goto done;
    }

    tokenizer = (mano_text_tokenizer_t *)calloc(1U, sizeof *tokenizer);

    if (tokenizer == NULL) {
        goto done;
    }

    if (strcmp(pre_name, "qwen2") == 0) {
        tokenizer->pre = MANO_TEXT_PRE_QWEN2;
    } else if (strcmp(pre_name, "hunyuan-dense") == 0) {
        tokenizer->pre = MANO_TEXT_PRE_HUNYUAN_DENSE;
    } else {
        goto done;
    }

    vocab = mano_text_bpe_vocab_create(gguf);

    if (vocab == NULL) {
        goto done;
    }

    const uint32_t vocab_size = mano_text_bpe_vocab_size(vocab);
    tokenizer->vocab = vocab;
    tokenizer->bos_id_value = vocab_size > 11U ? 11 : -1;
    tokenizer->eos_id_value = vocab_size > 11U ? 11 : -1;

    int64_t value = 0;

    if (mano_gguf_read_int64(gguf, KV_BOS_ID, sizeof KV_BOS_ID - 1U, &value) ==
            MANO_OK &&
        value >= 0 && (uint64_t)value < (uint64_t)vocab_size) {
        tokenizer->bos_id_value = value;
    }

    if (mano_gguf_read_int64(gguf, KV_EOS_ID, sizeof KV_EOS_ID - 1U, &value) ==
            MANO_OK &&
        value >= 0 && (uint64_t)value < (uint64_t)vocab_size) {
        tokenizer->eos_id_value = value;
    }

    bool flag = false;

    if (mano_gguf_read_bool(gguf, KV_ADD_BOS, sizeof KV_ADD_BOS - 1U, &flag) ==
        MANO_OK) {
        tokenizer->add_bos_value = flag;
    }

    if (mano_gguf_read_bool(gguf, KV_ADD_EOS, sizeof KV_ADD_EOS - 1U, &flag) ==
        MANO_OK) {
        tokenizer->add_eos_value = flag;
    }

    mano_gguf_destroy(gguf);
    return tokenizer;

done:
    mano_text_bpe_vocab_destroy(vocab);

    free(tokenizer);
    mano_gguf_destroy(gguf);
    return NULL;
}

void mano_text_tokenizer_destroy(mano_text_tokenizer_t *tokenizer) {
    if (tokenizer == NULL) {
        return;
    }

    mano_text_bpe_vocab_destroy(tokenizer->vocab);
    free(tokenizer);
}

uint32_t
mano_text_tokenizer_vocab_size(const mano_text_tokenizer_t *tokenizer) {
    return tokenizer == NULL ? 0U : mano_text_bpe_vocab_size(tokenizer->vocab);
}

int64_t mano_text_tokenizer_bos_id(const mano_text_tokenizer_t *tokenizer) {
    return tokenizer == NULL ? -1 : tokenizer->bos_id_value;
}

int64_t mano_text_tokenizer_eos_id(const mano_text_tokenizer_t *tokenizer) {
    return tokenizer == NULL ? -1 : tokenizer->eos_id_value;
}

bool mano_text_tokenizer_add_bos(const mano_text_tokenizer_t *tokenizer) {
    return tokenizer != NULL && tokenizer->add_bos_value;
}

mano_status_t mano_text_tokenizer_encode(const mano_text_tokenizer_t *tokenizer,
                                         const char *text, size_t text_size,
                                         bool parse_special, bool add_special,
                                         uint32_t **out_ids,
                                         size_t *out_count) {
    if (out_ids != NULL) {
        *out_ids = NULL;
    }

    if (out_count != NULL) {
        *out_count = 0U;
    }

    if (tokenizer == NULL || out_ids == NULL || out_count == NULL ||
        (text == NULL && text_size != 0U) || text_size > MAX_TEXT_SIZE) {
        return MANO_ERR_INVALID;
    }

    mano_text_id_list_t output = {0};
    mano_text_fragment_list_t fragments = {0};
    mano_status_t status = MANO_OK;

    if (add_special && tokenizer->add_bos_value &&
        tokenizer->bos_id_value >= 0) {
        status =
            mano_text_id_list_push(&output, (uint32_t)tokenizer->bos_id_value);
    }

    if (status == MANO_OK && text_size != 0U) {
        const mano_text_fragment_t whole = {
            .is_token = false,
            .id = 0U,
            .offset = 0U,
            .length = (uint64_t)text_size,
        };

        status = fragment_list_push(&fragments, &whole);

        if (status == MANO_OK) {
            status = partition_specials(tokenizer->vocab, text, parse_special,
                                        &fragments);
        }

        for (size_t f = 0U; status == MANO_OK && f < fragments.count; ++f) {
            const mano_text_fragment_t *fragment = &fragments.items[f];

            if (fragment->is_token) {
                status = mano_text_id_list_push(&output, fragment->id);
                continue;
            }

            const mano_text_window_t word = {
                .offset = fragment->offset,
                .length = fragment->length,
            };

            mano_text_window_t *spans = NULL;
            size_t span_count = 0U;

            status = mano_text_pretokenize(tokenizer->pre, text, text_size,
                                           word, &spans, &span_count);

            for (size_t s = 0U; status == MANO_OK && s < span_count; ++s) {
                status = mano_text_bpe_vocab_encode_word(
                    tokenizer->vocab, text, text_size, spans[s], &output);
            }

            free(spans);
        }
    }

    if (status == MANO_OK && add_special && tokenizer->add_eos_value &&
        tokenizer->eos_id_value >= 0) {
        status =
            mano_text_id_list_push(&output, (uint32_t)tokenizer->eos_id_value);
    }

    if (status == MANO_OK) {
        status = mano_text_id_list_reserve(&output, 1U);
    }

    fragment_list_clear(&fragments);

    if (status != MANO_OK) {
        free(output.items);
        return status;
    }

    *out_ids = output.items;
    *out_count = output.count;
    return MANO_OK;
}

const char *
mano_text_tokenizer_token_text(const mano_text_tokenizer_t *tokenizer,
                               uint32_t id) {
    return tokenizer == NULL
               ? NULL
               : mano_text_bpe_vocab_text(tokenizer->vocab, id, NULL);
}

mano_status_t mano_text_tokenizer_decode(const mano_text_tokenizer_t *tokenizer,
                                         const uint32_t *tokens,
                                         size_t token_count, bool special,
                                         char **out_text) {
    if (out_text != NULL) {
        *out_text = NULL;
    }

    if (tokenizer == NULL || out_text == NULL ||
        (tokens == NULL && token_count != 0U)) {
        return MANO_ERR_INVALID;
    }

    const uint32_t vocab_size = mano_text_bpe_vocab_size(tokenizer->vocab);
    mano_text_byte_list_t out = {0};
    mano_status_t status = MANO_OK;

    for (size_t i = 0U; i < token_count && status == MANO_OK; ++i) {
        if (tokens[i] >= vocab_size) {
            status = MANO_ERR_INVALID;
            break;
        }

        status = mano_text_bpe_vocab_append_piece(tokenizer->vocab, tokens[i],
                                                  special, &out);
    }

    if (status == MANO_OK) {
        status = mano_text_byte_list_terminate(&out);
    }

    if (status != MANO_OK) {
        free(out.items);
        return status;
    }

    *out_text = out.items;
    return MANO_OK;
}
