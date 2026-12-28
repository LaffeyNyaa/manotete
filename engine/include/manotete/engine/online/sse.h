#ifndef MANOTETE_ENGINE_ONLINE_SSE_H
#define MANOTETE_ENGINE_ONLINE_SSE_H

#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/online/sse_types.h"

namespace manotete::engine::online {
/// Incremental state that turns streamed bytes into complete events.
class sse_decoder {
  public:
    std::string line;
    std::string event;
    std::string data;
    bool has_event = false;
    bool has_data = false;
    bool after_carriage_return = false;

    /// Set once a line or event payload exceeded `sse_line_limit_bytes` or
    /// `sse_data_limit_bytes`; the decoder then buffers nothing more and its
    /// caller must treat the stream as failed.
    bool overflowed = false;

    /// Feeds raw bytes into the decoder and appends every completed event.
    /// Once `overflowed` is set the bytes are discarded, so an oversized line
    /// is never accumulated.
    /// @throws std::bad_alloc when a container or string grows.
    void feed(std::string_view bytes, std::vector<sse_event> &out_events);

  private:
    void process_field(std::string_view field);
    void finish_line(std::vector<sse_event> &out_events);
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_SSE_H
