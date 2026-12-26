#ifndef MANOTETE_TESTS_TEST_STREAM_H
#define MANOTETE_TESTS_TEST_STREAM_H

#include <SDL3/SDL.h>

namespace manotete::tests {
/// An unbound SDL_AudioStream for mixer tests: set_stream() queries the device
/// through SDL, so a bit-cast pointer into the mixer is not a valid stand-in.
class test_stream {
  public:
    test_stream();
    ~test_stream();

    /// Hands the stream to a mixer, which owns and destroys it from then on.
    SDL_AudioStream *release();

    test_stream(const test_stream &) = delete;
    test_stream &operator=(const test_stream &) = delete;
    test_stream(test_stream &&) = delete;
    test_stream &operator=(test_stream &&) = delete;

  private:
    SDL_AudioStream *handle_ = nullptr;
};
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_STREAM_H
