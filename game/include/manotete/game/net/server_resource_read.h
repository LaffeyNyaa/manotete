#ifndef MANOTETE_GAME_NET_SERVER_RESOURCE_READ_H
#define MANOTETE_GAME_NET_SERVER_RESOURCE_READ_H

#include <string_view>

#include "manotete/game/net/server.h"

/** The one read warning the room's download and read sources share: a cached
    file that cannot be served is reported from both halves, and the interval
    below keeps one broken file from filling the log. */
namespace manotete::game::net {
/** Reports a cache file the room can no longer read; the requesting client
    retries the transfer, so one line per interval says the same thing. */
void warn_read_failed(server_state &state, std::string_view path);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_RESOURCE_READ_H
