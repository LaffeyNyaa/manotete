#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "manotete/inference/text/tokenizer_state.h"

namespace manotete::inference::text {
namespace {
struct chunk_list {
    std::vector<std::uint64_t> starts;
    std::vector<std::uint64_t> ends;
};

void chunk_list_push(chunk_list &list, std::uint64_t start, std::uint64_t end) {
    list.starts.push_back(start);
    list.ends.push_back(end);
}

std::uint16_t cpt_flags_at(std::span<const std::uint32_t> cpts,
                           std::uint64_t pos) {
    if (pos >= cpts.size()) {
        return 0;
    }

    return unicode_cpt_flags(
        cpts.subspan(static_cast<std::size_t>(pos), 1).front());
}

std::uint32_t cpt_at(std::span<const std::uint32_t> cpts, std::uint64_t pos) {
    if (pos >= cpts.size()) {
        return 0;
    }

    return cpts.subspan(static_cast<std::size_t>(pos), 1).front();
}

/**
 * Position plus the values read from it. The scanners test the same code point
 * repeatedly, so the lookups are taken once per step and passed as one block;
 * bundling them also keeps an index from being exchanged with a flag word.
 */
struct qwen2_step {
    std::span<const std::uint32_t> cpts;
    std::uint64_t pos = 0;
    std::uint32_t cpt = 0;
    std::uint16_t flags = 0;
};

std::uint16_t qwen2_flags_at(const qwen2_step &step, std::uint64_t at) {
    return cpt_flags_at(step.cpts, at);
}

/** Contraction: `'s`, `'t`, ... end after two code points, `'re` after three.
 */
std::optional<std::uint64_t> qwen2_apostrophe(const qwen2_step &step) {
    if (step.cpt != '\'' || step.pos + 1 >= step.cpts.size()) {
        return std::nullopt;
    }

    const std::uint32_t cpt_next =
        unicode_tolower(cpt_at(step.cpts, step.pos + 1));

    const std::uint32_t cpt_next_next =
        step.pos + 2 < step.cpts.size()
            ? unicode_tolower(cpt_at(step.cpts, step.pos + 2))
            : 0;

    if (cpt_next == 's' || cpt_next == 't' || cpt_next == 'm' ||
        cpt_next == 'd') {
        return step.pos + 2;
    }

    if ((cpt_next == 'r' && cpt_next_next == 'e') ||
        (cpt_next == 'v' && cpt_next_next == 'e') ||
        (cpt_next == 'l' && cpt_next_next == 'l')) {
        return step.pos + 3;
    }

    return std::nullopt;
}

/** A word: the letter run starting here, also when the next code point is one.
 */
std::optional<std::uint64_t> qwen2_letter_run(const qwen2_step &step) {
    const bool breaks = step.cpt == '\r' || step.cpt == '\n' ||
                        (step.flags & unicode_flag_number) != 0;

    const bool letters =
        (step.flags & unicode_flag_letter) != 0 ||
        (qwen2_flags_at(step, step.pos + 1) & unicode_flag_letter) != 0;

    if (breaks || !letters) {
        return std::nullopt;
    }

    std::uint64_t pos = step.pos + 1;

    while ((qwen2_flags_at(step, pos) & unicode_flag_letter) != 0) {
        pos++;
    }

    return pos;
}

/**
 * Runs of punctuation and symbols. A space is absorbed into the run that
 * follows it, and a trailing newline sequence is kept with the same chunk.
 */
std::optional<std::uint64_t> qwen2_symbol_run(const qwen2_step &step) {
    const std::uint16_t initial_flags =
        step.cpt == ' ' ? qwen2_flags_at(step, step.pos + 1) : step.flags;

    const bool stops =
        (initial_flags & (unicode_flag_whitespace | unicode_flag_letter |
                          unicode_flag_number)) != 0;

    if (stops || step.flags == 0) {
        return std::nullopt;
    }

    std::uint64_t pos = step.pos + (step.cpt == ' ' ? 1 : 0);
    std::uint16_t flags2 = initial_flags;

    while ((flags2 & (unicode_flag_whitespace | unicode_flag_letter |
                      unicode_flag_number)) == 0 &&
           flags2 != 0) {
        pos++;
        flags2 = qwen2_flags_at(step, pos);
    }

    while (pos < step.cpts.size() &&
           (cpt_at(step.cpts, pos) == '\r' || cpt_at(step.cpts, pos) == '\n')) {
        pos++;
    }

    return pos;
}

/**
 * Whitespace run: a chunk ends just after the last newline it contains, so the
 * line break stays attached to what preceded it.
 */
std::optional<std::uint64_t> qwen2_newline_run(const qwen2_step &step) {
    std::uint64_t num_whitespaces = 0;
    std::uint64_t last_end_r_or_n = 0;

    while ((qwen2_flags_at(step, step.pos + num_whitespaces) &
            unicode_flag_whitespace) != 0) {
        const std::uint32_t cpt2 =
            cpt_at(step.cpts, step.pos + num_whitespaces);

        if (cpt2 == '\r' || cpt2 == '\n') {
            last_end_r_or_n = step.pos + num_whitespaces + 1;
        }

        num_whitespaces++;
    }

    if (last_end_r_or_n > 0) {
        return last_end_r_or_n;
    }

    if (num_whitespaces > 1 && step.pos + num_whitespaces < step.cpts.size()) {
        return step.pos + num_whitespaces - 1;
    }

    if (num_whitespaces > 0) {
        return step.pos + num_whitespaces;
    }

    return std::nullopt;
}

void pretokenize_qwen2(std::span<const std::uint32_t> cpts,
                       chunk_list &chunks) {
    std::uint64_t pos = 0;

    while (pos < cpts.size()) {
        const qwen2_step step{
            .cpts = cpts,
            .pos = pos,
            .cpt = cpt_at(cpts, pos),
            .flags = unicode_cpt_flags(cpt_at(cpts, pos)),
        };

        std::optional<std::uint64_t> end = qwen2_apostrophe(step);

        if (!end.has_value()) {
            end = qwen2_letter_run(step);
        }

        if (!end.has_value() && (step.flags & unicode_flag_number) != 0) {
            end = step.pos + 1;
        }

        if (!end.has_value()) {
            end = qwen2_symbol_run(step);
        }

        if (!end.has_value()) {
            end = qwen2_newline_run(step);
        }

        pos = end.value_or(step.pos + 1);
        chunk_list_push(chunks, step.pos, pos);
    }
}

bool is_hy_ascii_punct(std::uint32_t cpt) {
    return (cpt >= 0x21u && cpt <= 0x2Fu) || (cpt >= 0x3Au && cpt <= 0x40u) ||
           (cpt >= 0x5Bu && cpt <= 0x60u) || (cpt >= 0x7Bu && cpt <= 0x7Eu);
}

bool is_ascii_letter(std::uint32_t cpt) {
    return (cpt >= 0x41u && cpt <= 0x5Au) || (cpt >= 0x61u && cpt <= 0x7Au);
}

bool is_hy_cjk(std::uint32_t cpt) {
    return (cpt >= 0x4E00u && cpt <= 0x9FA5u) ||
           (cpt >= 0x3040u && cpt <= 0x309Fu) ||
           (cpt >= 0x30A0u && cpt <= 0x30FFu);
}

/** Position plus the values read from it, as the qwen2 scanner does. */
struct hy_step {
    std::span<const std::uint32_t> cpts;
    std::uint64_t end = 0;
    std::uint64_t pos = 0;
    std::uint32_t cpt = 0;
    std::uint16_t flags = 0;
};

std::uint16_t hy_flags_at(const hy_step &step, std::uint64_t at) {
    return at < step.end ? unicode_cpt_flags(cpt_at(step.cpts, at)) : 0;
}

std::uint64_t hy_match_numbers(std::span<const std::uint32_t> cpts,
                               std::uint64_t end, std::uint64_t pos) {
    if ((unicode_cpt_flags(cpt_at(cpts, pos)) & unicode_flag_number) == 0) {
        return 0;
    }

    std::uint64_t j = pos + 1;

    while (j < end && j - pos < 3 &&
           (unicode_cpt_flags(cpt_at(cpts, j)) & unicode_flag_number) != 0) {
        j++;
    }

    return j - pos;
}

std::uint64_t hy_match_cjk(std::span<const std::uint32_t> cpts,
                           std::uint64_t end, std::uint64_t pos) {
    if (!is_hy_cjk(cpt_at(cpts, pos))) {
        return 0;
    }

    std::uint64_t j = pos + 1;

    while (j < end && is_hy_cjk(cpt_at(cpts, j))) {
        j++;
    }

    return j - pos;
}

/** Punctuation followed by ASCII letters, which reads as one Latin word. */
std::uint64_t hy_punct_word(const hy_step &step) {
    if (!is_hy_ascii_punct(step.cpt)) {
        return 0;
    }

    std::uint64_t j = step.pos + 1;

    while (j < step.end && is_ascii_letter(cpt_at(step.cpts, j))) {
        j++;
    }

    return j > step.pos + 1 ? j - step.pos : 0;
}

/**
 * Letters that begin right after a separator the main class does not cover:
 * the separator alone never forms a chunk.
 */
std::uint64_t hy_trailing_word(const hy_step &step) {
    const bool breaks =
        step.cpt == '\r' || step.cpt == '\n' ||
        (step.flags & (unicode_flag_letter | unicode_flag_punctuation |
                       unicode_flag_symbol)) != 0;

    const bool next_word =
        step.pos + 1 < step.end &&
        (hy_flags_at(step, step.pos + 1) &
         (unicode_flag_letter | unicode_flag_accent_mark)) != 0;

    if (breaks || !next_word) {
        return 0;
    }

    std::uint64_t j = step.pos + 1;

    while (j < step.end &&
           (hy_flags_at(step, j) &
            (unicode_flag_letter | unicode_flag_accent_mark)) != 0) {
        j++;
    }

    return j - step.pos;
}

std::uint64_t hy_letter_run(const hy_step &step) {
    if ((step.flags & (unicode_flag_letter | unicode_flag_accent_mark)) == 0) {
        return 0;
    }

    std::uint64_t j = step.pos + 1;

    while (j < step.end &&
           (hy_flags_at(step, j) &
            (unicode_flag_letter | unicode_flag_accent_mark)) != 0) {
        j++;
    }

    return j - step.pos;
}

/** A space plus the punctuation run behind it, keeping trailing newlines. */
std::uint64_t hy_symbol_run(const hy_step &step) {
    std::uint64_t j = step.pos + (step.cpt == ' ' ? 1 : 0);

    if (j >= step.end || (hy_flags_at(step, j) & (unicode_flag_punctuation |
                                                  unicode_flag_symbol)) == 0) {
        return 0;
    }

    while (j < step.end &&
           (hy_flags_at(step, j) &
            (unicode_flag_punctuation | unicode_flag_symbol)) != 0) {
        j++;
    }

    while (j < step.end &&
           (cpt_at(step.cpts, j) == '\r' || cpt_at(step.cpts, j) == '\n')) {
        j++;
    }

    return j - step.pos;
}

/**
 * Whitespace run, cut before the last newline so a line break attaches to the
 * text that follows rather than the text it ends.
 */
std::uint64_t hy_newline_run(const hy_step &step) {
    std::uint64_t ws_end = step.pos;

    while (ws_end < step.end &&
           (hy_flags_at(step, ws_end) & unicode_flag_whitespace) != 0) {
        ws_end++;
    }

    for (std::uint64_t m = ws_end; m-- > step.pos;) {
        if (cpt_at(step.cpts, m) == '\r' || cpt_at(step.cpts, m) == '\n') {
            std::uint64_t j = m;

            while (j < step.end && (cpt_at(step.cpts, j) == '\r' ||
                                    cpt_at(step.cpts, j) == '\n')) {
                j++;
            }

            return j - step.pos;
        }
    }

    if (ws_end == step.end) {
        return ws_end - step.pos;
    }

    if (ws_end - step.pos > 1) {
        return ws_end - step.pos - 1;
    }

    if (ws_end > step.pos) {
        return ws_end - step.pos;
    }

    return 0;
}

std::uint64_t hy_match_main(std::span<const std::uint32_t> cpts,
                            std::uint64_t end, std::uint64_t pos) {
    const std::uint32_t cpt = cpt_at(cpts, pos);

    const hy_step step{
        .cpts = cpts,
        .end = end,
        .pos = pos,
        .cpt = cpt,
        .flags = unicode_cpt_flags(cpt),
    };

    std::uint64_t length = hy_punct_word(step);

    if (length == 0) {
        length = hy_trailing_word(step);
    }

    if (length == 0) {
        length = hy_letter_run(step);
    }

    if (length == 0) {
        length = hy_symbol_run(step);
    }

    if (length == 0) {
        length = hy_newline_run(step);
    }

    return length;
}

using hy_match_fn = std::uint64_t (*)(std::span<const std::uint32_t> cpts,
                                      std::uint64_t end, std::uint64_t pos);

void hy_split_pass(chunk_list &out, std::span<const std::uint32_t> cpts,
                   const chunk_list &in, hy_match_fn match) {
    for (std::uint64_t r = 0; r < in.starts.size(); r++) {
        const std::uint64_t region_start = in.starts.at(r);
        const std::uint64_t region_end = in.ends.at(r);
        std::uint64_t gap = region_start;
        std::uint64_t pos = region_start;

        while (pos < region_end) {
            std::uint64_t len = match(cpts, region_end, pos);

            if (len > 0) {
                if (gap < pos) {
                    chunk_list_push(out, gap, pos);
                }

                chunk_list_push(out, pos, pos + len);
                pos += len;
                gap = pos;
            } else {
                pos++;
            }
        }

        if (gap < region_end) {
            chunk_list_push(out, gap, region_end);
        }
    }
}
} // namespace

std::vector<text_window> pretokenize(pre mode, std::string_view text,
                                     const text_window &word) {
    std::vector<text_window> spans;

    if (word.length == 0) {
        return spans;
    }

    // One bounded window: the decoder stops where this word stops, so a
    // multi-byte unit straddling the end is rejected, as before.
    const std::string_view bound = text.substr(0, word.offset + word.length);

    std::vector<std::uint32_t> cpts(word.length);
    std::vector<std::uint64_t> offsets(word.length + 1);
    std::uint64_t count = 0;
    std::uint64_t byte_pos = word.offset;

    while (byte_pos < word.offset + word.length) {
        std::uint32_t cpt = 0xFFFDu;
        const std::uint64_t start = byte_pos;
        unicode_cpt_from_utf8(bound, &byte_pos, &cpt);
        offsets.at(count) = start;
        cpts.at(count) = cpt;
        count++;
    }

    offsets.at(count) = byte_pos;

    const std::span<const std::uint32_t> cpt_view{
        cpts.data(), static_cast<std::size_t>(count)};

    chunk_list chunks;

    if (mode == pre::Qwen2) {
        pretokenize_qwen2(cpt_view, chunks);
    } else {
        chunk_list pass1;
        chunk_list pass2;
        chunk_list pass3;
        chunk_list_push(pass1, 0, count);
        hy_split_pass(pass2, cpt_view, pass1, hy_match_numbers);
        hy_split_pass(pass3, cpt_view, pass2, hy_match_cjk);
        hy_split_pass(chunks, cpt_view, pass3, hy_match_main);
    }

    spans.reserve(chunks.starts.size());

    for (std::size_t i = 0; i < chunks.starts.size(); i++) {
        spans.push_back(text_window{
            .offset = offsets.at(chunks.starts.at(i)),
            .length =
                offsets.at(chunks.ends.at(i)) - offsets.at(chunks.starts.at(i)),
        });
    }

    return spans;
}
} // namespace manotete::inference::text
