#ifndef MANO_ENGINE_NETWORK_RELIABLE_H
#define MANO_ENGINE_NETWORK_RELIABLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/network/net_types.h"

/// Receives one datagram the reliable layer wants on the wire. Returning false
/// stops the current pump early.
typedef bool (*mano_net_emit_fn_t)(void *user, const uint8_t *data,
                                   size_t size);

/// Receives one fully reassembled message; `data` is borrowed and stays valid
/// only until the callback returns.
typedef void (*mano_net_deliver_fn_t)(void *user, uint32_t type,
                                      const uint8_t *data, size_t size);

/// Resets an outbox to an empty stream.
void mano_net_outbox_init(mano_net_outbox_t *outbox);

/// Releases every queued fragment and resets the outbox.
void mano_net_outbox_clear(mano_net_outbox_t *outbox);

/// Queues one message, split into fragments; the payload is copied.
/// @return OK, ERR_RANGE when the message is too large, or ERR_ALLOC when
/// memory runs out.
mano_status_t mano_net_outbox_send(mano_net_outbox_t *outbox, uint32_t type,
                                   const void *data, size_t size);

/// Builds datagrams for fragments the window now admits and fragments whose
/// retransmission delay has expired, reporting each through `emit`.
void mano_net_outbox_pump(mano_net_outbox_t *outbox, uint64_t now_ms,
                          uint8_t channel, mano_net_emit_fn_t emit, void *user);

/// Drops acknowledged fragments and updates the round-trip estimate.
void mano_net_outbox_on_ack(mano_net_outbox_t *outbox, uint32_t cum_seq,
                            uint64_t ack_bits, uint64_t now_ms);

/// @return Bytes queued or on the wire and not yet acknowledged, capped at
/// `cap`.
size_t mano_net_outbox_pending_bytes(const mano_net_outbox_t *outbox,
                                     size_t cap);

/// Resets an inbox to an empty stream.
void mano_net_inbox_init(mano_net_inbox_t *inbox);

/// Releases every buffer and resets the inbox.
void mano_net_inbox_clear(mano_net_inbox_t *inbox);

/// Feeds one received fragment; delivers a completed message through
/// `deliver` and drops expired unreliable reassemblies.
void mano_net_inbox_receive(mano_net_inbox_t *inbox, bool reliable,
                            uint32_t seq, uint32_t type, uint16_t frag_index,
                            uint16_t frag_count, uint32_t total_size,
                            const uint8_t *payload, size_t size,
                            uint64_t now_ms, mano_net_deliver_fn_t deliver,
                            void *user);

/// Reports the acknowledgment state the remote peer should be told about:
/// everything below `cum_seq` is delivered, `ack_bits` marks the next 64.
void mano_net_inbox_ack_state(const mano_net_inbox_t *inbox, uint32_t *cum_seq,
                              uint64_t *ack_bits);

#endif // MANO_ENGINE_NETWORK_RELIABLE_H
