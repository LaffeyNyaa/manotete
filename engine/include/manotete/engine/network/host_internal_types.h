#ifndef MANOTETE_ENGINE_NETWORK_HOST_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_NETWORK_HOST_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::engine::network {
/// The fixed prefix of every packet: the message type a receiver dispatches on
/// and the payload length that follows it on the wire.
struct message_header {
    std::uint32_t type = 0;
    std::uint32_t size = 0;
};
} // namespace manotete::engine::network

#endif // MANOTETE_ENGINE_NETWORK_HOST_INTERNAL_TYPES_H
