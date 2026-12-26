#ifndef MANOTETE_ENGINE_ONLINE_SSE_TYPES_H
#define MANOTETE_ENGINE_ONLINE_SSE_TYPES_H

#include <cstddef>
#include <string>

namespace manotete::engine::online {
/// Longest single SSE line the decoder buffers. A real event is a short JSON
/// envelope or one base64 audio chunk per line, far under 256 KiB; anything
/// longer means a provider sent an unterminated line, so the decoder stops
/// instead of buffering the rest of the stream.
inline constexpr std::size_t sse_line_limit_bytes = std::size_t{256} * 1024;

/// Longest `data:` payload of one event the decoder assembles across its
/// lines. 1 MiB is the practical upper bound of one base64-encoded audio
/// event, so a larger accumulation can only be a broken or hostile stream.
inline constexpr std::size_t sse_data_limit_bytes = std::size_t{1024} * 1024;

/// One complete server-sent event.
struct sse_event {
    std::string event;
    std::string data;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_SSE_TYPES_H
