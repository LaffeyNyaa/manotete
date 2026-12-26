#ifndef MANOTETE_ENGINE_PLATFORM_RAW_ZLIB_H
#define MANOTETE_ENGINE_PLATFORM_RAW_ZLIB_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "manotete/engine/core/bytes.h"

namespace manotete::engine::platform::archive::detail {
/// One raw zlib transfer: the stream, its single output window and the input
/// wiring both directions share, so inflate and deflate keep the same chunk
/// size and zlib always shuts down through the destructor.
class raw_zlib {
  public:
    /// @throws std::bad_alloc when the stream state cannot be allocated.
    raw_zlib();

    ~raw_zlib();

    raw_zlib(const raw_zlib &) = delete;
    raw_zlib &operator=(const raw_zlib &) = delete;
    raw_zlib(raw_zlib &&) = delete;
    raw_zlib &operator=(raw_zlib &&) = delete;

    /// Opens the stream to inflate one header-less DEFLATE input.
    bool start_inflate(core::const_byte_span source);

    /// Opens the stream to produce one header-less DEFLATE output.
    bool start_deflate(core::const_byte_span source);

    /// Runs one zlib step into the output window and reports how many bytes it
    /// produced beside the returned status.
    int step(int flush, std::size_t &produced);

    /// The bytes the last step produced, borrowed from the output window and
    /// valid only until the next step.
    [[nodiscard]] std::span<const std::uint8_t>
    produced(std::size_t count) const;

    /// @return True when the last step consumed every input byte while the
    /// output window still had room, so the stream waits for input the caller
    /// never supplied.
    [[nodiscard]] bool wants_more_input() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::platform::archive::detail

#endif // MANOTETE_ENGINE_PLATFORM_RAW_ZLIB_H
