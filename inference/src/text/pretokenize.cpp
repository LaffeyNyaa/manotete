#include <cstddef>
#include <cstdint>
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

std::uint16_t cpt_flags_at(const std::uint32_t *cpts, std::uint64_t count,
                           std::uint64_t pos) {
    if (pos >= count) {
        return 0;
    }

    return unicode_cpt_flags(cpts[pos]);
}

void pretokenize_qwen2(const std::uint32_t *cpts, std::uint64_t count,
                       chunk_list &chunks) {
    std::uint64_t pos = 0;

    while (pos < count) {
        const std::uint64_t start = pos;
        const std::uint32_t cpt = cpts[pos];
        const std::uint16_t flags = unicode_cpt_flags(cpt);

        if (cpt == '\'' && pos + 1 < count) {
            const std::uint32_t cpt_next = unicode_tolower(cpts[pos + 1]);

            const std::uint32_t cpt_next_next =
                pos + 2 < count ? unicode_tolower(cpts[pos + 2]) : 0;

            if (cpt_next == 's' || cpt_next == 't' || cpt_next == 'm' ||
                cpt_next == 'd') {
                pos += 2;
                chunk_list_push(chunks, start, pos);
                continue;
            }

            if ((cpt_next == 'r' && cpt_next_next == 'e') ||
                (cpt_next == 'v' && cpt_next_next == 'e') ||
                (cpt_next == 'l' && cpt_next_next == 'l')) {
                pos += 3;
                chunk_list_push(chunks, start, pos);
                continue;
            }
        }

        if (!(cpt == '\r' || cpt == '\n' || (flags & unicode_flag_number))) {
            if ((flags & unicode_flag_letter) ||
                (cpt_flags_at(cpts, count, pos + 1) & unicode_flag_letter)) {
                pos++;

                while (cpt_flags_at(cpts, count, pos) & unicode_flag_letter) {
                    pos++;
                }

                chunk_list_push(chunks, start, pos);
                continue;
            }
        }

        if (flags & unicode_flag_number) {
            pos++;
            chunk_list_push(chunks, start, pos);
            continue;
        }

        {
            std::uint16_t flags2 =
                cpt == ' ' ? cpt_flags_at(cpts, count, pos + 1) : flags;

            if (!((flags2 & unicode_flag_whitespace) |
                  (flags2 & unicode_flag_letter) |
                  (flags2 & unicode_flag_number)) &&
                flags != 0) {
                pos += cpt == ' ' ? 1 : 0;

                while (!((flags2 & unicode_flag_whitespace) |
                         (flags2 & unicode_flag_letter) |
                         (flags2 & unicode_flag_number)) &&
                       flags2 != 0) {
                    pos++;
                    flags2 = cpt_flags_at(cpts, count, pos);
                }

                while (pos < count &&
                       (cpts[pos] == '\r' || cpts[pos] == '\n')) {
                    pos++;
                }

                chunk_list_push(chunks, start, pos);
                continue;
            }
        }

        {
            std::uint64_t num_whitespaces = 0;
            std::uint64_t last_end_r_or_n = 0;

            while (cpt_flags_at(cpts, count, pos + num_whitespaces) &
                   unicode_flag_whitespace) {
                const std::uint32_t cpt2 = cpts[pos + num_whitespaces];

                if (cpt2 == '\r' || cpt2 == '\n') {
                    last_end_r_or_n = pos + num_whitespaces + 1;
                }

                num_whitespaces++;
            }

            if (last_end_r_or_n > 0) {
                pos = last_end_r_or_n;
                chunk_list_push(chunks, start, pos);
                continue;
            }

            if (num_whitespaces > 1 && pos + num_whitespaces < count) {
                pos += num_whitespaces - 1;
                chunk_list_push(chunks, start, pos);
                continue;
            }

            if (num_whitespaces > 0) {
                pos += num_whitespaces;
                chunk_list_push(chunks, start, pos);
                continue;
            }
        }

        pos++;
        chunk_list_push(chunks, start, pos);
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

std::uint64_t hy_match_numbers(const std::uint32_t *cpts, std::uint64_t end,
                               std::uint64_t pos) {
    if (!(unicode_cpt_flags(cpts[pos]) & unicode_flag_number)) {
        return 0;
    }

    std::uint64_t j = pos + 1;

    while (j < end && j - pos < 3 &&
           (unicode_cpt_flags(cpts[j]) & unicode_flag_number)) {
        j++;
    }

    return j - pos;
}

std::uint64_t hy_match_cjk(const std::uint32_t *cpts, std::uint64_t end,
                           std::uint64_t pos) {
    if (!is_hy_cjk(cpts[pos])) {
        return 0;
    }

    std::uint64_t j = pos + 1;

    while (j < end && is_hy_cjk(cpts[j])) {
        j++;
    }

    return j - pos;
}

std::uint64_t hy_match_main(const std::uint32_t *cpts, std::uint64_t end,
                            std::uint64_t pos) {
    const std::uint32_t cpt = cpts[pos];
    const std::uint16_t flags = unicode_cpt_flags(cpt);

    if (is_hy_ascii_punct(cpt)) {
        std::uint64_t j = pos + 1;

        while (j < end && is_ascii_letter(cpts[j])) {
            j++;
        }

        if (j > pos + 1) {
            return j - pos;
        }
    }

    if (!(cpt == '\r' || cpt == '\n' ||
          (flags & (unicode_flag_letter | unicode_flag_punctuation |
                    unicode_flag_symbol)))) {
        if (pos + 1 < end &&
            (unicode_cpt_flags(cpts[pos + 1]) &
             (unicode_flag_letter | unicode_flag_accent_mark))) {
            std::uint64_t j = pos + 1;

            while (j < end &&
                   (unicode_cpt_flags(cpts[j]) &
                    (unicode_flag_letter | unicode_flag_accent_mark))) {
                j++;
            }

            return j - pos;
        }
    }

    if (flags & (unicode_flag_letter | unicode_flag_accent_mark)) {
        std::uint64_t j = pos + 1;

        while (j < end && (unicode_cpt_flags(cpts[j]) &
                           (unicode_flag_letter | unicode_flag_accent_mark))) {
            j++;
        }

        return j - pos;
    }

    {
        std::uint64_t j = pos + (cpt == ' ' ? 1 : 0);

        if (j < end && (unicode_cpt_flags(cpts[j]) &
                        (unicode_flag_punctuation | unicode_flag_symbol))) {
            while (j < end &&
                   (unicode_cpt_flags(cpts[j]) &
                    (unicode_flag_punctuation | unicode_flag_symbol))) {
                j++;
            }

            while (j < end && (cpts[j] == '\r' || cpts[j] == '\n')) {
                j++;
            }

            return j - pos;
        }
    }

    {
        std::uint64_t ws_end = pos;

        while (ws_end < end &&
               (unicode_cpt_flags(cpts[ws_end]) & unicode_flag_whitespace)) {
            ws_end++;
        }

        for (std::uint64_t m = ws_end; m-- > pos;) {
            if (cpts[m] == '\r' || cpts[m] == '\n') {
                std::uint64_t j = m;

                while (j < end && (cpts[j] == '\r' || cpts[j] == '\n')) {
                    j++;
                }

                return j - pos;
            }
        }

        if (ws_end == end) {
            return ws_end - pos;
        }

        if (ws_end - pos > 1) {
            return ws_end - pos - 1;
        }

        if (ws_end > pos) {
            return ws_end - pos;
        }
    }

    return 0;
}

using hy_match_fn = std::uint64_t (*)(const std::uint32_t *cpts,
                                      std::uint64_t end, std::uint64_t pos);

void hy_split_pass(chunk_list &out, const std::uint32_t *cpts,
                   const chunk_list &in, hy_match_fn match) {
    for (std::uint64_t r = 0; r < in.starts.size(); r++) {
        const std::uint64_t region_start = in.starts[r];
        const std::uint64_t region_end = in.ends[r];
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

std::vector<byte_span> pretokenize(pre mode, const char *text,
                                   std::uint64_t offset, std::uint64_t length) {
    std::vector<byte_span> spans;

    if (length == 0) {
        return spans;
    }

    std::vector<std::uint32_t> cpts(length);
    std::vector<std::uint64_t> offsets(length + 1);
    std::uint64_t count = 0;
    std::uint64_t byte_pos = offset;

    while (byte_pos < offset + length) {
        std::uint32_t cpt = 0xFFFDu;
        const std::uint64_t start = byte_pos;
        unicode_cpt_from_utf8(text, offset + length, &byte_pos, &cpt);
        offsets[count] = start;
        cpts[count] = cpt;
        count++;
    }

    offsets[count] = byte_pos;

    chunk_list chunks;

    if (mode == pre::Qwen2) {
        pretokenize_qwen2(cpts.data(), count, chunks);
    } else {
        chunk_list pass1;
        chunk_list pass2;
        chunk_list pass3;
        chunk_list_push(pass1, 0, count);
        hy_split_pass(pass2, cpts.data(), pass1, hy_match_numbers);
        hy_split_pass(pass3, cpts.data(), pass2, hy_match_cjk);
        hy_split_pass(chunks, cpts.data(), pass3, hy_match_main);
    }

    spans.reserve(chunks.starts.size());

    for (std::size_t i = 0; i < chunks.starts.size(); i++) {
        spans.push_back(byte_span{.offset = offsets[chunks.starts[i]],
                                  .length = offsets[chunks.ends[i]] -
                                            offsets[chunks.starts[i]]});
    }

    return spans;
}
} // namespace manotete::inference::text
