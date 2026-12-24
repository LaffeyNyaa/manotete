#ifndef MANOTETE_GAME_VIDEO_PCM_BLOCK_READER_H
#define MANOTETE_GAME_VIDEO_PCM_BLOCK_READER_H

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <memory>
#include <vector>

namespace manotete::game::video {
/// Reads one interleaved PCM block from a stream and zero-fills the tail when
/// the stream ends before the block is complete.
class pcm_block_reader {
  public:
    explicit pcm_block_reader(std::istream &pcm);
    pcm_block_reader(const pcm_block_reader &) = delete;
    pcm_block_reader &operator=(const pcm_block_reader &) = delete;
    pcm_block_reader(pcm_block_reader &&) = delete;
    pcm_block_reader &operator=(pcm_block_reader &&) = delete;
    ~pcm_block_reader();

    /// Reads `frames * 2` samples into `buffer` and returns how many samples
    /// actually came from the stream; the rest of `buffer` is zeroed.
    std::size_t read(std::vector<std::int16_t> &buffer, std::size_t frames);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::video

#endif // MANOTETE_GAME_VIDEO_PCM_BLOCK_READER_H
