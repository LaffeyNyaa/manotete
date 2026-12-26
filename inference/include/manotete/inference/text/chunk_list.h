#ifndef MANOTETE_INFERENCE_TEXT_CHUNK_LIST_H
#define MANOTETE_INFERENCE_TEXT_CHUNK_LIST_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace manotete::inference::text::detail {
/// The pretokenizer's result: one half-open code point range per chunk. The two
/// vectors advance together, so appending is the only way to add a chunk and a
/// range can never arrive without its partner.
class chunk_list {
  public:
    /// @param start First code point of the chunk.
    /// @param end One past the last code point of the chunk.
    /// @throws std::bad_alloc when a vector grows.
    void push(std::uint64_t start, std::uint64_t end);

    /// @return How many chunks the list holds.
    [[nodiscard]] std::size_t count() const;

    /// @param index Chunk position, below count().
    /// @return First code point of that chunk.
    [[nodiscard]] std::uint64_t start(std::size_t index) const;

    /// @param index Chunk position, below count().
    /// @return One past the last code point of that chunk.
    [[nodiscard]] std::uint64_t end(std::size_t index) const;

  private:
    std::vector<std::uint64_t> starts_;
    std::vector<std::uint64_t> ends_;
};
} // namespace manotete::inference::text::detail

#endif // MANOTETE_INFERENCE_TEXT_CHUNK_LIST_H
