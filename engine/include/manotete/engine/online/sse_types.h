#ifndef MANOTETE_ENGINE_ONLINE_SSE_TYPES_H
#define MANOTETE_ENGINE_ONLINE_SSE_TYPES_H

#include <string>

namespace manotete::engine::online {
/// One complete server-sent event.
struct sse_event {
    std::string event;
    std::string data;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_SSE_TYPES_H
