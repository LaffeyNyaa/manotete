#ifndef MANOTETE_INFERENCE_TEXT_TEXT_WINDOW_H
#define MANOTETE_INFERENCE_TEXT_TEXT_WINDOW_H

#include <cstdint>

namespace manotete::inference::text {
/** Packed so a word's byte offset and byte length cannot be exchanged. */
struct text_window {
    std::uint64_t offset;
    std::uint64_t length;
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_TEXT_WINDOW_H
