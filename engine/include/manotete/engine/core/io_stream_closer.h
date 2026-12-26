#ifndef MANOTETE_ENGINE_CORE_IO_STREAM_CLOSER_H
#define MANOTETE_ENGINE_CORE_IO_STREAM_CLOSER_H

#include <SDL3/SDL.h>

namespace manotete::engine::core::detail {
/// Closes an SDL stream when the owning pointer lets it go, so a read that
/// fails on the way out still releases the handle.
struct io_stream_closer {
    /// @param stream The open stream to close; the owner never holds null.
    void operator()(SDL_IOStream *stream) const;
};
} // namespace manotete::engine::core::detail

#endif // MANOTETE_ENGINE_CORE_IO_STREAM_CLOSER_H
