#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "manotete/inference/text/pretokenizer.h"

namespace manotete::inference::text {
struct pretokenizer::impl {
    std::vector<std::uint32_t> cpts;
    std::vector<std::uint64_t> offsets;
    chunk_list chunks;
};

pretokenizer::pretokenizer() : impl_(std::make_unique<impl>()) {}

pretokenizer::~pretokenizer() = default;

pretokenizer::pretokenizer(pretokenizer &&other) noexcept = default;
pretokenizer &pretokenizer::operator=(pretokenizer &&other) noexcept = default;

std::vector<text_window> pretokenizer::pretokenize(pre mode,
                                                   std::string_view text,
                                                   const text_window &word) {
    std::vector<text_window> spans;
    impl state;

    if (word.length == 0) {
        return spans;
    }

    // One bounded window: the decoder stops where this word stops, so a
    // multi-byte unit straddling the end is rejected, as before.
    const std::string_view bound = text.substr(0, word.offset + word.length);

    state.cpts.resize(word.length);
    state.offsets.resize(word.length + 1);
    std::uint64_t count = 0;
    std::uint64_t byte_pos = word.offset;

    while (byte_pos < word.offset + word.length) {
        std::uint32_t cpt = 0xFFFDU;
        const std::uint64_t start = byte_pos;
        unicode_codec::cpt_from_utf8(bound, &byte_pos, &cpt);
        state.offsets.at(count) = start;
        state.cpts.at(count) = cpt;
        count++;
    }

    state.offsets.at(count) = byte_pos;

    const std::span<const std::uint32_t> cpt_view{
        state.cpts.data(), static_cast<std::size_t>(count)};

    if (mode == pre::Qwen2) {
        pretokenize_qwen2(cpt_view, state.chunks);
    } else {
        chunk_list pass1;
        chunk_list pass2;
        chunk_list pass3;
        pass1.push(0, count);
        hy_split_pass(pass2, cpt_view, pass1, pretokenizer::hy_match_numbers);
        hy_split_pass(pass3, cpt_view, pass2, pretokenizer::hy_match_cjk);

        hy_split_pass(state.chunks, cpt_view, pass3,
                      pretokenizer::hy_match_main);
    }

    spans.reserve(state.chunks.count());

    for (std::size_t i = 0; i < state.chunks.count(); i++) {
        spans.push_back(text_window{
            .offset = state.offsets.at(state.chunks.start(i)),
            .length = state.offsets.at(state.chunks.end(i)) -
                      state.offsets.at(state.chunks.start(i)),
        });
    }

    return spans;
}
} // namespace manotete::inference::text
