#ifndef MANOTETE_ENGINE_ONLINE_HTTP_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_ONLINE_HTTP_INTERNAL_TYPES_H

#include <functional>
#include <string_view>

#include <curl/curl.h>

#include "manotete/engine/online/http_types.h"

namespace manotete::engine::online {
/// The state one libcurl transfer shares with its callbacks: who to ask before
/// consuming a chunk, where to deliver bytes and headers, and the handle whose
/// response code the header callback reads. libcurl hands the callbacks a bare
/// void pointer, so this is the one shape both sides agree on.
struct transfer_context {
    const std::function<bool()> *cancelled = nullptr;
    const std::function<void(std::string_view)> *on_bytes = nullptr;
    const std::function<void(const http_response &)> *on_response = nullptr;
    CURL *curl = nullptr;
    bool handler_failed = false;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_HTTP_INTERNAL_TYPES_H
