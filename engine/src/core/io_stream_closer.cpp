#include "manotete/engine/core/io_stream_closer.h"

#include <SDL3/SDL.h>

namespace manotete::engine::core {
void io_stream_closer::operator()(SDL_IOStream *stream) const {
    SDL_CloseIO(stream);
}
} // namespace manotete::engine::core
