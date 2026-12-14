#ifndef MANOTETE_GAME_NET_SERVER_ADDRESS_H
#define MANOTETE_GAME_NET_SERVER_ADDRESS_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::game::net {
/** The port a join address uses when it does not carry one. */
inline constexpr std::uint16_t default_join_port = 13131u;

/** Buffer capacity of a canonical `host:port`, terminator included; the join
    screen's address field holds exactly this much. */
inline constexpr std::size_t server_address_capacity = 64;

/** Parses `host[:port]` from user input, writing the host and the port into the
    caller's buffer; the port defaults when the text omits one. */
bool parse_server_address(std::string_view text, char *host,
                          std::size_t capacity, std::uint16_t &port);

/** Builds the canonical `host:port` form from an already parsed address. */
std::string make_server_address(std::string_view host, std::uint16_t port);

/** Canonicalizes user input, returning an empty string when it is not a valid
    address. The settings and the join list store only canonical addresses. */
std::string canonical_server_address(std::string_view text);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_ADDRESS_H
