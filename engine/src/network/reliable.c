#include "manotete/engine/network/reliable.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/network/wire.h"

static uint8_t *payload_copy(const void *data, size_t offset, size_t size) {
    uint8_t *copy = malloc(size != 0U ? size : 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size != 0U) {
        memcpy(copy, (const uint8_t *)data + offset, size);
    }

    return copy;
}

static uint64_t retransmit_delay_ms(const mano_net_outbox_t *outbox) {
    uint64_t delay = (uint64_t)outbox->rtt_ms * 2ULL + 100ULL;

    if (delay < MANO_NET_RETRANSMIT_MIN_MS) {
        delay = MANO_NET_RETRANSMIT_MIN_MS;
    }

    if (delay > MANO_NET_RETRANSMIT_MAX_MS) {
        delay = MANO_NET_RETRANSMIT_MAX_MS;
    }

    return delay;
}

static mano_status_t ensure_fragment_room(mano_net_outbox_t *outbox) {
    if (outbox->count < outbox->capacity) {
        return MANO_OK;
    }

    const size_t capacity =
        outbox->capacity != 0U ? outbox->capacity * 2U : 16U;

    mano_net_fragment_t *items =
        realloc(outbox->items, capacity * sizeof(*items));

    if (items == NULL) {
        return MANO_ERR_ALLOC;
    }

    outbox->items = items;
    outbox->capacity = capacity;

    return MANO_OK;
}

void mano_net_outbox_init(mano_net_outbox_t *outbox) {
    memset(outbox, 0, sizeof(*outbox));
    outbox->rtt_ms = 150U;
}

void mano_net_outbox_clear(mano_net_outbox_t *outbox) {
    for (size_t index = 0U; index < outbox->count; ++index) {
        free(outbox->items[index].data);
    }

    free(outbox->items);
    mano_net_outbox_init(outbox);
}

mano_status_t mano_net_outbox_send(mano_net_outbox_t *outbox, uint32_t type,
                                   const void *data, size_t size) {
    if (size > MANO_NET_MAX_MESSAGE_SIZE || (size != 0U && data == NULL)) {
        return MANO_ERR_RANGE;
    }

    const uint16_t frag_count =
        (uint16_t)((size + MANO_NET_FRAGMENT_SIZE - 1U) /
                   MANO_NET_FRAGMENT_SIZE);

    for (uint16_t index = 0U; index < frag_count; ++index) {
        const size_t offset = (size_t)index * MANO_NET_FRAGMENT_SIZE;

        size_t payload = size - offset;

        if (payload > MANO_NET_FRAGMENT_SIZE) {
            payload = MANO_NET_FRAGMENT_SIZE;
        }

        if (ensure_fragment_room(outbox) != MANO_OK) {
            return MANO_ERR_ALLOC;
        }

        uint8_t *copy = payload_copy(data, offset, payload);

        if (copy == NULL) {
            return MANO_ERR_ALLOC;
        }

        mano_net_fragment_t *fragment = &outbox->items[outbox->count++];
        memset(fragment, 0, sizeof(*fragment));
        fragment->seq = outbox->next_seq++;
        fragment->type = type;
        fragment->total_size = (uint32_t)size;
        fragment->frag_index = index;
        fragment->frag_count = frag_count;
        fragment->data = copy;
        fragment->size = payload;
    }

    return MANO_OK;
}

// The buffer is sized for the largest datagram the layer ever builds: a full
// fragment payload plus a DATA header.
static bool emit_fragment(mano_net_fragment_t *fragment, uint8_t channel,
                          uint64_t now_ms, mano_net_emit_fn_t emit,
                          void *user) {
    uint8_t datagram[MANO_NET_BASE_HEADER_SIZE + MANO_NET_DATA_HEADER_EXTRA +
                     MANO_NET_FRAGMENT_SIZE];

    const size_t header = mano_net_wire_data(
        datagram, sizeof(datagram), channel, fragment->seq, fragment->type,
        fragment->frag_index, fragment->frag_count, fragment->total_size);

    if (header == 0U) {
        return true;
    }

    memcpy(datagram + header, fragment->data, fragment->size);

    if (!emit(user, datagram, header + fragment->size)) {
        return false;
    }

    fragment->last_send_ms = now_ms;
    fragment->sent = true;

    return true;
}

void mano_net_outbox_pump(mano_net_outbox_t *outbox, uint64_t now_ms,
                          uint8_t channel, mano_net_emit_fn_t emit,
                          void *user) {
    const uint64_t delay = retransmit_delay_ms(outbox);

    for (size_t index = 0U; index < outbox->count; ++index) {
        mano_net_fragment_t *fragment = &outbox->items[index];

        if (!fragment->sent) {
            // Fragments leave in order, so the first one the window cannot
            // admit holds every fragment behind it.
            if (outbox->sent_bytes + fragment->size > MANO_NET_WINDOW_BYTES) {
                break;
            }

            if (!emit_fragment(fragment, channel, now_ms, emit, user)) {
                return;
            }

            outbox->sent_bytes += fragment->size;

            continue;
        }

        if (now_ms - fragment->last_send_ms >= delay) {
            if (!emit_fragment(fragment, channel, now_ms, emit, user)) {
                return;
            }

            ++fragment->retries;
        }
    }
}

// A fragment acked before any retransmission gives a round-trip sample; a
// retransmitted fragment says nothing, since the ack may answer any attempt.
static void note_rtt(mano_net_outbox_t *outbox,
                     const mano_net_fragment_t *fragment, uint64_t now_ms) {
    if (!fragment->sent || fragment->retries != 0U ||
        fragment->last_send_ms > now_ms) {
        return;
    }

    const uint32_t sample = (uint32_t)(now_ms - fragment->last_send_ms);
    outbox->rtt_ms = (outbox->rtt_ms * 3U + sample) / 4U;
}

void mano_net_outbox_on_ack(mano_net_outbox_t *outbox, uint32_t cum_seq,
                            uint64_t ack_bits, uint64_t now_ms) {
    size_t kept = 0U;

    for (size_t index = 0U; index < outbox->count; ++index) {
        mano_net_fragment_t *fragment = &outbox->items[index];

        bool acked = fragment->seq < cum_seq;

        if (!acked && fragment->seq > cum_seq &&
            fragment->seq < cum_seq + 1U + MANO_NET_ACK_BITS) {
            acked = (ack_bits >> (fragment->seq - cum_seq - 1U)) & 1ULL;
        }

        if (acked) {
            if (fragment->sent) {
                outbox->sent_bytes -= fragment->size;
            }

            note_rtt(outbox, fragment, now_ms);
            free(fragment->data);

            continue;
        }

        outbox->items[kept++] = *fragment;
    }

    outbox->count = kept;
}

size_t mano_net_outbox_pending_bytes(const mano_net_outbox_t *outbox,
                                     size_t cap) {
    size_t total = 0U;

    for (size_t index = 0U; index < outbox->count; ++index) {
        total += outbox->items[index].size;

        if (total >= cap) {
            return total;
        }
    }

    return total;
}

void mano_net_inbox_init(mano_net_inbox_t *inbox) {
    memset(inbox, 0, sizeof(*inbox));
}

void mano_net_inbox_clear(mano_net_inbox_t *inbox) {
    for (size_t index = 0U; index < inbox->pending_count; ++index) {
        free(inbox->pending[index].data);
    }

    free(inbox->pending);

    for (size_t index = 0U; index < inbox->partial_count; ++index) {
        free(inbox->partials[index].data);
        free(inbox->partials[index].have);
    }

    free(inbox->partials);
    mano_net_inbox_init(inbox);
}

static mano_net_partial_t *find_partial(mano_net_inbox_t *inbox,
                                        uint32_t base_seq) {
    for (size_t index = 0U; index < inbox->partial_count; ++index) {
        if (inbox->partials[index].base_seq == base_seq) {
            return &inbox->partials[index];
        }
    }

    return NULL;
}

static mano_net_pending_t *find_pending(const mano_net_inbox_t *inbox,
                                        uint32_t seq) {
    for (size_t index = 0U; index < inbox->pending_count; ++index) {
        if (inbox->pending[index].seq == seq) {
            return &inbox->pending[index];
        }
    }

    return NULL;
}

static void drop_partial(mano_net_inbox_t *inbox, mano_net_partial_t *partial) {
    free(partial->data);
    free(partial->have);
    *partial = inbox->partials[inbox->partial_count - 1U];
    --inbox->partial_count;
}

static void drop_pending(mano_net_inbox_t *inbox, mano_net_pending_t *pending) {
    free(pending->data);
    *pending = inbox->pending[inbox->pending_count - 1U];
    --inbox->pending_count;
}

static bool grow_pending(mano_net_inbox_t *inbox) {
    if (inbox->pending_count < inbox->pending_capacity) {
        return true;
    }

    const size_t capacity =
        inbox->pending_capacity != 0U ? inbox->pending_capacity * 2U : 16U;

    mano_net_pending_t *pending =
        realloc(inbox->pending, capacity * sizeof(*pending));

    if (pending == NULL) {
        return false;
    }

    inbox->pending = pending;
    inbox->pending_capacity = capacity;

    return true;
}

static bool grow_partials(mano_net_inbox_t *inbox) {
    if (inbox->partial_count < inbox->partial_capacity) {
        return true;
    }

    const size_t capacity =
        inbox->partial_capacity != 0U ? inbox->partial_capacity * 2U : 4U;

    mano_net_partial_t *partials =
        realloc(inbox->partials, capacity * sizeof(*partials));

    if (partials == NULL) {
        return false;
    }

    inbox->partials = partials;
    inbox->partial_capacity = capacity;

    return true;
}

// A reliable partial is only hopeless once every fragment it needs already
// fell behind the delivery cursor; a partial whose base lies behind the
// cursor may still be waiting for fragments ahead of it.
static bool partial_is_hopeless(const mano_net_partial_t *partial,
                                uint32_t next_seq) {
    return partial->reliable &&
           (uint64_t)partial->base_seq + partial->frag_count <= next_seq;
}

static void expire_partials(mano_net_inbox_t *inbox, uint64_t now_ms) {
    for (size_t index = 0U; index < inbox->partial_count;) {
        mano_net_partial_t *partial = &inbox->partials[index];

        if (partial_is_hopeless(partial, inbox->next_seq) ||
            (!partial->reliable &&
             now_ms - partial->created_ms > MANO_NET_UNRELIABLE_TTL_MS)) {
            drop_partial(inbox, partial);
            continue;
        }

        ++index;
    }
}

static mano_status_t insert_pending(mano_net_inbox_t *inbox, uint32_t seq,
                                    uint32_t type, uint16_t frag_index,
                                    uint16_t frag_count, uint32_t total_size,
                                    const uint8_t *payload, size_t size) {
    if (!grow_pending(inbox)) {
        return MANO_ERR_ALLOC;
    }

    uint8_t *copy = payload_copy(payload, 0U, size);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_net_pending_t *pending = &inbox->pending[inbox->pending_count++];
    pending->seq = seq;
    pending->type = type;
    pending->total_size = total_size;
    pending->frag_index = frag_index;
    pending->frag_count = frag_count;
    pending->data = copy;
    pending->size = size;

    return MANO_OK;
}

static bool copy_into_partial(mano_net_partial_t *partial, uint16_t frag_index,
                              const uint8_t *payload, size_t size) {
    if (partial->have[frag_index]) {
        return true;
    }

    const size_t offset = (size_t)frag_index * MANO_NET_FRAGMENT_SIZE;
    memcpy(partial->data + offset, payload, size);
    partial->have[frag_index] = true;
    ++partial->have_count;

    return true;
}

static bool feed_fragment(mano_net_inbox_t *inbox, bool reliable, uint32_t seq,
                          uint32_t type, uint16_t frag_index,
                          uint16_t frag_count, uint32_t total_size,
                          const uint8_t *payload, size_t size, uint64_t now_ms,
                          mano_net_deliver_fn_t deliver, void *user) {
    const uint32_t base_seq = seq - frag_index;
    mano_net_partial_t *partial = find_partial(inbox, base_seq);

    if (partial == NULL) {
        if (!grow_partials(inbox)) {
            return false;
        }

        partial = &inbox->partials[inbox->partial_count++];
        memset(partial, 0, sizeof(*partial));
        partial->base_seq = base_seq;
        partial->type = type;
        partial->total_size = total_size;
        partial->frag_count = frag_count;
        partial->reliable = reliable;
        partial->created_ms = now_ms;
        partial->data = malloc(total_size != 0U ? total_size : 1U);
        partial->have = calloc(frag_count, sizeof(*partial->have));

        if (partial->data == NULL || partial->have == NULL) {
            drop_partial(inbox, partial);
            return false;
        }
    }

    if (!copy_into_partial(partial, frag_index, payload, size)) {
        return false;
    }

    if (partial->have_count < partial->frag_count) {
        return true;
    }

    deliver(user, partial->type, partial->data, partial->total_size);
    drop_partial(inbox, partial);

    return true;
}

// Consumes the contiguous run of buffered fragments that now sits at
// `next_seq`, feeding each into its message's reassembly.
static void drain_pending(mano_net_inbox_t *inbox, bool reliable,
                          uint64_t now_ms, mano_net_deliver_fn_t deliver,
                          void *user) {
    for (;;) {
        mano_net_pending_t *pending = find_pending(inbox, inbox->next_seq);

        if (pending == NULL) {
            break;
        }

        const uint32_t seq = pending->seq;
        const uint32_t type = pending->type;
        const uint32_t total_size = pending->total_size;
        const uint16_t frag_index = pending->frag_index;
        const uint16_t frag_count = pending->frag_count;
        const uint8_t *payload = pending->data;
        const size_t size = pending->size;
        bool alive = true;

        ++inbox->next_seq;

        // The payload is copied into its reassembly before the pending entry
        // is freed, so the pointer never dangles.
        if (!feed_fragment(inbox, reliable, seq, type, frag_index, frag_count,
                           total_size, payload, size, now_ms, deliver, user)) {
            alive = false;
        }

        drop_pending(inbox, find_pending(inbox, seq));

        if (!alive) {
            break;
        }
    }
}

void mano_net_inbox_receive(mano_net_inbox_t *inbox, bool reliable,
                            uint32_t seq, uint32_t type, uint16_t frag_index,
                            uint16_t frag_count, uint32_t total_size,
                            const uint8_t *payload, size_t size,
                            uint64_t now_ms, mano_net_deliver_fn_t deliver,
                            void *user) {
    expire_partials(inbox, now_ms);

    if (frag_count == 0U || frag_index >= frag_count ||
        total_size > MANO_NET_MAX_MESSAGE_SIZE) {
        return;
    }

    const size_t offset = (size_t)frag_index * MANO_NET_FRAGMENT_SIZE;

    const size_t expected =
        frag_index + 1U < frag_count
            ? (size_t)MANO_NET_FRAGMENT_SIZE
            : (total_size > offset ? total_size - offset : 0U);

    if (size != expected) {
        return;
    }

    if (!reliable) {
        (void)feed_fragment(inbox, false, seq, type, frag_index, frag_count,
                            total_size, payload, size, now_ms, deliver, user);

        return;
    }

    if (seq < inbox->next_seq) {
        return;
    }

    if (seq > inbox->next_seq) {
        insert_pending(inbox, seq, type, frag_index, frag_count, total_size,
                       payload, size);

        return;
    }

    ++inbox->next_seq;

    (void)feed_fragment(inbox, reliable, seq, type, frag_index, frag_count,
                        total_size, payload, size, now_ms, deliver, user);

    drain_pending(inbox, reliable, now_ms, deliver, user);
}

void mano_net_inbox_ack_state(const mano_net_inbox_t *inbox, uint32_t *cum_seq,
                              uint64_t *ack_bits) {
    *cum_seq = inbox->next_seq;
    *ack_bits = 0ULL;

    for (uint32_t bit = 0U; bit < MANO_NET_ACK_BITS; ++bit) {
        if (find_pending(inbox, inbox->next_seq + 1U + bit) != NULL) {
            *ack_bits |= 1ULL << bit;
        }
    }
}
