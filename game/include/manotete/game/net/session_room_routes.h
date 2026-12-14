#ifndef MANOTETE_GAME_NET_SESSION_ROOM_ROUTES_H
#define MANOTETE_GAME_NET_SESSION_ROOM_ROUTES_H

#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/session.h"

/** The uniform route table the client's room message sources share: one handler
    per wire value, each reading one fixed message behind its own size floor, so
    no handler can read a field the sender never wrote. A source that owns its
    own group of messages hands them back through its own entry point, which
    keeps the table an array of plain pointers. */
namespace manotete::game::net {
/** One table row's function: every handler takes the raw packet and its length
    so the table itself stays a uniform array of pointers. */
using room_handler = void (*)(session &session_data, const void *data,
                              std::size_t size);

/** One row of a route table: the wire value and the handler that applies it. */
struct room_route {
    msg type;
    room_handler handler;
};

/** Reads one fixed message behind its size floor and hands the parsed struct to
    `handler`, so no handler can read a field the sender never wrote. A handler
    that also needs the variable tail after the fixed struct (a resource chunk's
    bytes, a role history's lines) takes the two extra arguments and bounds the
    tail itself. The floor here is the message's own size, which is the same
    value `message_min_sizes` in `protocol.cpp` holds for this type; the
    dispatcher in `session_messages.cpp` has already enforced it once, and this
    second check keeps the table honest for a direct caller. */
template <typename message_type, typename handler_type>
void dispatch_one(session &session_data, const void *data, std::size_t size,
                  handler_type handler) {
    if (size < sizeof(message_type)) {
        return;
    }

    const auto *message = static_cast<const message_type *>(data);

    if constexpr (std::is_invocable_v<handler_type, session &,
                                      const message_type &,
                                      const std::uint8_t *, std::size_t>) {
        const std::span<const std::uint8_t> tail =
            std::span<const std::uint8_t>{
                static_cast<const std::uint8_t *>(data), size}

                .subspan(sizeof(message_type));

        handler(session_data, *message, tail.data(), tail.size());
    } else {
        handler(session_data, *message);
    }
}

/** Binds one typed handler into the table's uniform pointer, which is why the
    routes never repeat the size check or the cast. */
template <typename message_type, auto handler>
void room_trampoline(session &session_data, const void *data,
                     std::size_t size) {
    dispatch_one<message_type>(session_data, data, size, handler);
}

/** Applies one catalog, upload or resource message; false means the wire value
    belongs to another source's table, so the caller keeps looking. */
bool handle_catalog_room_message(session &session_data, std::uint32_t type,
                                 const void *data, std::size_t size);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_ROOM_ROUTES_H
