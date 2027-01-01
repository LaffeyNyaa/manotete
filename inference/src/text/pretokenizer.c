#include "manotete/inference/text/pretokenizer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/inference/text/chunk_list.h"
#include "manotete/inference/text/text_window.h"
#include "manotete/inference/text/tokenizer_state.h"

typedef uint64_t (*mano_text_match_fn_t)(const uint32_t *cpts, uint64_t end,
                                         uint64_t pos);

typedef struct {
    const uint32_t *cpts;
    uint64_t count;
    uint64_t pos;
    uint32_t cpt;
    uint16_t flags;
} qwen2_step_t;

typedef struct {
    const uint32_t *cpts;
    uint64_t end;
    uint64_t pos;
    uint32_t cpt;
    uint16_t flags;
} hy_step_t;

static uint32_t cpt_at(const uint32_t *cpts, uint64_t count, uint64_t pos) {
    return pos >= count ? 0U : cpts[pos];
}

static uint16_t cpt_flags_at(const uint32_t *cpts, uint64_t count,
                             uint64_t pos) {
    return pos >= count ? 0U : mano_text_unicode_cpt_flags(cpts[pos]);
}

static uint16_t qwen2_flags_at(const qwen2_step_t *step, uint64_t at) {
    return cpt_flags_at(step->cpts, step->count, at);
}

static bool qwen2_apostrophe(const qwen2_step_t *step, uint64_t *out_end) {
    if (step->cpt != '\'' || step->pos + 1U >= step->count) {
        return false;
    }

    const uint32_t cpt_next = mano_text_unicode_tolower(
        cpt_at(step->cpts, step->count, step->pos + 1U));

    const uint32_t cpt_next_next =
        step->pos + 2U < step->count
            ? mano_text_unicode_tolower(
                  cpt_at(step->cpts, step->count, step->pos + 2U))
            : 0U;

    if (cpt_next == 's' || cpt_next == 't' || cpt_next == 'm' ||
        cpt_next == 'd') {
        *out_end = step->pos + 2U;
        return true;
    }

    if ((cpt_next == 'r' && cpt_next_next == 'e') ||
        (cpt_next == 'v' && cpt_next_next == 'e') ||
        (cpt_next == 'l' && cpt_next_next == 'l')) {
        *out_end = step->pos + 3U;
        return true;
    }

    return false;
}

static bool qwen2_letter_run(const qwen2_step_t *step, uint64_t *out_end) {
    const bool breaks = step->cpt == '\r' || step->cpt == '\n' ||
                        (step->flags & MANO_TEXT_UNICODE_FLAG_NUMBER) != 0U;

    const bool letters = (step->flags & MANO_TEXT_UNICODE_FLAG_LETTER) != 0U ||
                         (qwen2_flags_at(step, step->pos + 1U) &
                          MANO_TEXT_UNICODE_FLAG_LETTER) != 0U;

    if (breaks || !letters) {
        return false;
    }

    uint64_t pos = step->pos + 1U;

    while ((qwen2_flags_at(step, pos) & MANO_TEXT_UNICODE_FLAG_LETTER) != 0U) {
        pos++;
    }

    *out_end = pos;
    return true;
}

static bool qwen2_symbol_run(const qwen2_step_t *step, uint64_t *out_end) {
    const uint16_t initial_flags =
        step->cpt == ' ' ? qwen2_flags_at(step, step->pos + 1U) : step->flags;

    const uint16_t stops = MANO_TEXT_UNICODE_FLAG_WHITESPACE |
                           MANO_TEXT_UNICODE_FLAG_LETTER |
                           MANO_TEXT_UNICODE_FLAG_NUMBER;

    if ((initial_flags & stops) != 0U || step->flags == 0U) {
        return false;
    }

    uint64_t pos = step->pos + (step->cpt == ' ' ? 1U : 0U);
    uint16_t flags2 = initial_flags;

    while ((flags2 & stops) == 0U && flags2 != 0U) {
        pos++;
        flags2 = qwen2_flags_at(step, pos);
    }

    while (pos < step->count &&
           (cpt_at(step->cpts, step->count, pos) == '\r' ||
            cpt_at(step->cpts, step->count, pos) == '\n')) {
        pos++;
    }

    *out_end = pos;
    return true;
}

static bool qwen2_newline_run(const qwen2_step_t *step, uint64_t *out_end) {
    uint64_t num_whitespaces = 0U;
    uint64_t last_end_r_or_n = 0U;

    while ((qwen2_flags_at(step, step->pos + num_whitespaces) &
            MANO_TEXT_UNICODE_FLAG_WHITESPACE) != 0U) {
        const uint32_t cpt2 =
            cpt_at(step->cpts, step->count, step->pos + num_whitespaces);

        if (cpt2 == '\r' || cpt2 == '\n') {
            last_end_r_or_n = step->pos + num_whitespaces + 1U;
        }

        num_whitespaces++;
    }

    if (last_end_r_or_n > 0U) {
        *out_end = last_end_r_or_n;
        return true;
    }

    if (num_whitespaces > 1U && step->pos + num_whitespaces < step->count) {
        *out_end = step->pos + num_whitespaces - 1U;
        return true;
    }

    if (num_whitespaces > 0U) {
        *out_end = step->pos + num_whitespaces;
        return true;
    }

    return false;
}

static bool is_hy_ascii_punct(uint32_t cpt) {
    return (cpt >= 0x21U && cpt <= 0x2FU) || (cpt >= 0x3AU && cpt <= 0x40U) ||
           (cpt >= 0x5BU && cpt <= 0x60U) || (cpt >= 0x7BU && cpt <= 0x7EU);
}

static bool is_ascii_letter(uint32_t cpt) {
    return (cpt >= 0x41U && cpt <= 0x5AU) || (cpt >= 0x61U && cpt <= 0x7AU);
}

static bool is_hy_cjk(uint32_t cpt) {
    return (cpt >= 0x4E00U && cpt <= 0x9FA5U) ||
           (cpt >= 0x3040U && cpt <= 0x309FU) ||
           (cpt >= 0x30A0U && cpt <= 0x30FFU);
}

static uint32_t hy_cpt_at(const hy_step_t *step, uint64_t at) {
    return cpt_at(step->cpts, step->end, at);
}

static uint16_t hy_flags_at(const hy_step_t *step, uint64_t at) {
    return at < step->end ? mano_text_unicode_cpt_flags(hy_cpt_at(step, at))
                          : 0U;
}

static uint64_t hy_punct_word(const hy_step_t *step) {
    if (!is_hy_ascii_punct(step->cpt)) {
        return 0U;
    }

    uint64_t j = step->pos + 1U;

    while (j < step->end && is_ascii_letter(hy_cpt_at(step, j))) {
        j++;
    }

    return j > step->pos + 1U ? j - step->pos : 0U;
}

static uint64_t hy_trailing_word(const hy_step_t *step) {
    const uint16_t word_flags = MANO_TEXT_UNICODE_FLAG_LETTER |
                                MANO_TEXT_UNICODE_FLAG_PUNCTUATION |
                                MANO_TEXT_UNICODE_FLAG_SYMBOL;

    const bool breaks = step->cpt == '\r' || step->cpt == '\n' ||
                        (step->flags & word_flags) != 0U;

    const uint16_t next_flags =
        MANO_TEXT_UNICODE_FLAG_LETTER | MANO_TEXT_UNICODE_FLAG_ACCENT_MARK;

    const bool next_word =
        step->pos + 1U < step->end &&
        (hy_flags_at(step, step->pos + 1U) & next_flags) != 0U;

    if (breaks || !next_word) {
        return 0U;
    }

    uint64_t j = step->pos + 1U;

    while (j < step->end && (hy_flags_at(step, j) & next_flags) != 0U) {
        j++;
    }

    return j - step->pos;
}

static uint64_t hy_letter_run(const hy_step_t *step) {
    const uint16_t letter_flags =
        MANO_TEXT_UNICODE_FLAG_LETTER | MANO_TEXT_UNICODE_FLAG_ACCENT_MARK;

    if ((step->flags & letter_flags) == 0U) {
        return 0U;
    }

    uint64_t j = step->pos + 1U;

    while (j < step->end && (hy_flags_at(step, j) & letter_flags) != 0U) {
        j++;
    }

    return j - step->pos;
}

static uint64_t hy_symbol_run(const hy_step_t *step) {
    const uint16_t symbol_flags =
        MANO_TEXT_UNICODE_FLAG_PUNCTUATION | MANO_TEXT_UNICODE_FLAG_SYMBOL;

    uint64_t j = step->pos + (step->cpt == ' ' ? 1U : 0U);

    if (j >= step->end || (hy_flags_at(step, j) & symbol_flags) == 0U) {
        return 0U;
    }

    while (j < step->end && (hy_flags_at(step, j) & symbol_flags) != 0U) {
        j++;
    }

    while (j < step->end &&
           (hy_cpt_at(step, j) == '\r' || hy_cpt_at(step, j) == '\n')) {
        j++;
    }

    return j - step->pos;
}

static uint64_t hy_newline_run(const hy_step_t *step) {
    uint64_t ws_end = step->pos;

    while (ws_end < step->end && (hy_flags_at(step, ws_end) &
                                  MANO_TEXT_UNICODE_FLAG_WHITESPACE) != 0U) {
        ws_end++;
    }

    for (uint64_t m = ws_end; m-- > step->pos;) {
        if (hy_cpt_at(step, m) == '\r' || hy_cpt_at(step, m) == '\n') {
            uint64_t j = m;

            while (j < step->end &&
                   (hy_cpt_at(step, j) == '\r' || hy_cpt_at(step, j) == '\n')) {
                j++;
            }

            return j - step->pos;
        }
    }

    if (ws_end == step->end) {
        return ws_end - step->pos;
    }

    if (ws_end - step->pos > 1U) {
        return ws_end - step->pos - 1U;
    }

    if (ws_end > step->pos) {
        return ws_end - step->pos;
    }

    return 0U;
}

static uint64_t hy_match_numbers(const uint32_t *cpts, uint64_t end,
                                 uint64_t pos) {
    if ((mano_text_unicode_cpt_flags(cpt_at(cpts, end, pos)) &
         MANO_TEXT_UNICODE_FLAG_NUMBER) == 0U) {
        return 0U;
    }

    uint64_t j = pos + 1U;

    while (j < end && j - pos < 3U &&
           (mano_text_unicode_cpt_flags(cpt_at(cpts, end, j)) &
            MANO_TEXT_UNICODE_FLAG_NUMBER) != 0U) {
        j++;
    }

    return j - pos;
}

static uint64_t hy_match_cjk(const uint32_t *cpts, uint64_t end, uint64_t pos) {
    if (!is_hy_cjk(cpt_at(cpts, end, pos))) {
        return 0U;
    }

    uint64_t j = pos + 1U;

    while (j < end && is_hy_cjk(cpt_at(cpts, end, j))) {
        j++;
    }

    return j - pos;
}

static uint64_t hy_match_main(const uint32_t *cpts, uint64_t end,
                              uint64_t pos) {
    const uint32_t cpt = cpt_at(cpts, end, pos);

    const hy_step_t step = {
        .cpts = cpts,
        .end = end,
        .pos = pos,
        .cpt = cpt,
        .flags = mano_text_unicode_cpt_flags(cpt),
    };

    uint64_t length = hy_punct_word(&step);

    if (length == 0U) {
        length = hy_trailing_word(&step);
    }

    if (length == 0U) {
        length = hy_letter_run(&step);
    }

    if (length == 0U) {
        length = hy_symbol_run(&step);
    }

    if (length == 0U) {
        length = hy_newline_run(&step);
    }

    return length;
}

static mano_status_t pretokenize_qwen2(const uint32_t *cpts, uint64_t count,
                                       mano_text_chunk_list_t *chunks) {
    uint64_t pos = 0U;

    while (pos < count) {
        const qwen2_step_t step = {
            .cpts = cpts,
            .count = count,
            .pos = pos,
            .cpt = cpt_at(cpts, count, pos),
            .flags = mano_text_unicode_cpt_flags(cpt_at(cpts, count, pos)),
        };

        uint64_t next = 0U;

        if (!qwen2_apostrophe(&step, &next) &&
            !qwen2_letter_run(&step, &next)) {
            if ((step.flags & MANO_TEXT_UNICODE_FLAG_NUMBER) != 0U) {
                next = step.pos + 1U;
            } else if (!qwen2_symbol_run(&step, &next) &&
                       !qwen2_newline_run(&step, &next)) {
                next = step.pos + 1U;
            }
        }

        const mano_status_t status =
            mano_text_chunk_list_push(chunks, step.pos, next);

        if (status != MANO_OK) {
            return status;
        }

        pos = next;
    }

    return MANO_OK;
}

static mano_status_t hy_split_pass(mano_text_chunk_list_t *out,
                                   const uint32_t *cpts,
                                   const mano_text_chunk_list_t *in,
                                   mano_text_match_fn_t match) {
    for (size_t r = 0U; r < in->count; ++r) {
        const uint64_t region_start = in->starts[r];
        const uint64_t region_end = in->ends[r];
        uint64_t gap = region_start;
        uint64_t pos = region_start;

        while (pos < region_end) {
            const uint64_t len = match(cpts, region_end, pos);

            if (len > 0U) {
                if (gap < pos) {
                    const mano_status_t status =
                        mano_text_chunk_list_push(out, gap, pos);

                    if (status != MANO_OK) {
                        return status;
                    }
                }

                const mano_status_t status =
                    mano_text_chunk_list_push(out, pos, pos + len);

                if (status != MANO_OK) {
                    return status;
                }

                pos += len;
                gap = pos;
            } else {
                pos++;
            }
        }

        if (gap < region_end) {
            const mano_status_t status =
                mano_text_chunk_list_push(out, gap, region_end);

            if (status != MANO_OK) {
                return status;
            }
        }
    }

    return MANO_OK;
}

mano_status_t mano_text_pretokenize(mano_text_pre_t mode, const char *text,
                                    size_t text_size, mano_text_window_t word,
                                    mano_text_window_t **out_spans,
                                    size_t *out_count) {
    if (out_spans == NULL || out_count == NULL ||
        (text == NULL && text_size != 0U) || word.offset > text_size ||
        word.length > text_size - word.offset) {
        return MANO_ERR_INVALID;
    }

    *out_spans = NULL;
    *out_count = 0U;

    if (word.length == 0U) {
        return MANO_OK;
    }

    // One bounded window: a multi-byte unit straddling the word end is
    // rejected, and a malformed byte advances by one code point as before.
    const size_t bound = (size_t)(word.offset + word.length);
    uint32_t *cpts = (uint32_t *)malloc((size_t)word.length * sizeof(uint32_t));

    uint64_t *offsets =
        (uint64_t *)malloc(((size_t)word.length + 1U) * sizeof(uint64_t));

    if (cpts == NULL || offsets == NULL) {
        free(cpts);
        free(offsets);
        return MANO_ERR_ALLOC;
    }

    size_t byte_pos = (size_t)word.offset;
    uint64_t count = 0U;

    while (byte_pos < bound) {
        const size_t start = byte_pos;
        uint32_t cpt = 0xFFFDU;

        if (mano_text_unicode_cpt_from_utf8(text, bound, &byte_pos, &cpt) !=
            MANO_OK) {
            byte_pos = start + 1U;
        }

        offsets[count] = (uint64_t)start;
        cpts[count] = cpt;
        count++;
    }

    offsets[count] = (uint64_t)bound;

    mano_text_chunk_list_t chunks = {0};
    mano_status_t status = MANO_OK;

    if (mode == MANO_TEXT_PRE_QWEN2) {
        status = pretokenize_qwen2(cpts, count, &chunks);
    } else {
        mano_text_chunk_list_t pass1 = {0};
        mano_text_chunk_list_t pass2 = {0};
        mano_text_chunk_list_t pass3 = {0};

        status = mano_text_chunk_list_push(&pass1, 0U, count);

        if (status == MANO_OK) {
            status = hy_split_pass(&pass2, cpts, &pass1, hy_match_numbers);
        }

        if (status == MANO_OK) {
            status = hy_split_pass(&pass3, cpts, &pass2, hy_match_cjk);
        }

        if (status == MANO_OK) {
            status = hy_split_pass(&chunks, cpts, &pass3, hy_match_main);
        }

        mano_text_chunk_list_clear(&pass1);
        mano_text_chunk_list_clear(&pass2);
        mano_text_chunk_list_clear(&pass3);
    }

    if (status == MANO_OK && chunks.count != 0U) {
        if (chunks.count > SIZE_MAX / sizeof(mano_text_window_t)) {
            status = MANO_ERR_ALLOC;
        } else {
            mano_text_window_t *spans = (mano_text_window_t *)malloc(
                chunks.count * sizeof(mano_text_window_t));

            if (spans == NULL) {
                status = MANO_ERR_ALLOC;
            } else {
                for (size_t i = 0U; i < chunks.count; ++i) {
                    const uint64_t start = offsets[chunks.starts[i]];
                    spans[i].offset = start;
                    spans[i].length = offsets[chunks.ends[i]] - start;
                }

                *out_spans = spans;
                *out_count = chunks.count;
            }
        }
    }

    mano_text_chunk_list_clear(&chunks);
    free(cpts);
    free(offsets);
    return status;
}
