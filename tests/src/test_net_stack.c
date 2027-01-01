#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/network/net_types.h"
#include "manotete/engine/network/reliable.h"
#include "manotete/engine/network/wire.h"
#include "manotete/tests/test_harness.h"

// Collected datagrams from one pump, used as the in-memory wire between a
// sender outbox and a receiver inbox.
typedef struct {
    uint8_t **datagrams;
    size_t *sizes;
    size_t count;
    size_t capacity;
    // When set below the count, the datagram with this index is silently
    // dropped, standing in for a lost UDP packet.
    size_t drop_index;
} wire_sink_t;

// A sink that keeps every datagram.
static wire_sink_t sink_new(void) {
    wire_sink_t sink = {0};
    sink.drop_index = (size_t)-1;
    return sink;
}

static bool sink_emit(void *user, const uint8_t *data, size_t size) {
    wire_sink_t *sink = user;

    if (sink->count == sink->drop_index) {
        // The lost datagram still occupies its slot, holding NULL so the
        // sink's teardown never frees an uninitialized pointer.
        if (sink->count < sink->capacity) {
            sink->datagrams[sink->count] = NULL;
            sink->sizes[sink->count] = 0U;
        }

        ++sink->count;

        return true;
    }

    if (sink->count >= sink->capacity) {
        const size_t capacity =
            sink->capacity != 0U ? sink->capacity * 2U : 16U;
        uint8_t **datagrams =
            realloc(sink->datagrams, capacity * sizeof(*datagrams));
        size_t *sizes = realloc(sink->sizes, capacity * sizeof(*sizes));

        if (datagrams == NULL || sizes == NULL) {
            free(datagrams);
            free(sizes);
            return false;
        }

        sink->datagrams = datagrams;
        sink->sizes = sizes;
        sink->capacity = capacity;
    }

    uint8_t *copy = malloc(size);

    if (copy == NULL) {
        return false;
    }

    memcpy(copy, data, size);
    sink->datagrams[sink->count] = copy;
    sink->sizes[sink->count] = size;
    ++sink->count;

    return true;
}

// Delivered messages from one inbox pass.
typedef struct {
    uint32_t *types;
    size_t *sizes;
    uint8_t *joined;
    size_t joined_size;
    size_t count;
} deliver_sink_t;

static void sink_deliver(void *user, uint32_t type, const uint8_t *data,
                         size_t size) {
    deliver_sink_t *sink = user;

    uint8_t *joined = realloc(sink->joined, sink->joined_size + size);

    if (joined == NULL) {
        return;
    }

    memcpy(joined + sink->joined_size, data, size);
    sink->joined = joined;
    sink->joined_size += size;

    uint32_t *types = realloc(sink->types, (sink->count + 1U) * sizeof(*types));
    size_t *sizes = realloc(sink->sizes, (sink->count + 1U) * sizeof(*sizes));

    if (types != NULL) {
        sink->types = types;
    }

    if (sizes != NULL) {
        sink->sizes = sizes;
    }

    sink->types[sink->count] = type;
    sink->sizes[sink->count] = size;
    ++sink->count;
}

// Feeds every collected datagram into `inbox`, decoding the wire again; this
// is what the host does between socket and reassembly.
static void sink_into_inbox(const wire_sink_t *sink, mano_net_inbox_t *inbox,
                            bool reliable, uint64_t now_ms,
                            deliver_sink_t *delivered) {
    for (size_t index = 0U; index < sink->count; ++index) {
        mano_net_datagram_t datagram;

        if (mano_net_wire_decode(sink->datagrams[index], sink->sizes[index],
                                 &datagram) != MANO_OK ||
            datagram.cmd != MANO_NET_CMD_DATA) {
            continue;
        }

        mano_net_inbox_receive(inbox, reliable, datagram.seq, datagram.type,
                               datagram.frag_index, datagram.frag_count,
                               datagram.total_size, datagram.payload,
                               datagram.size, now_ms, sink_deliver, delivered);
    }
}

static void sink_free(wire_sink_t *sink) {
    for (size_t index = 0U; index < sink->count; ++index) {
        free(sink->datagrams[index]);
    }

    free(sink->datagrams);
    free(sink->sizes);
    memset(sink, 0, sizeof(*sink));
}

static void deliver_sink_free(deliver_sink_t *sink) {
    free(sink->joined);
    free(sink->types);
    free(sink->sizes);
    memset(sink, 0, sizeof(*sink));
}

// The id every test message uses; any nonzero value proves the type survives
// the wire.
static const uint32_t TEST_TYPE = 42U;

void mano_tests_net_wire(void) {
    uint8_t datagram[128];

    const size_t data_size = mano_net_wire_data(datagram, sizeof(datagram), 0U,
                                                7U, TEST_TYPE, 2U, 5U, 4321U);

    MANO_CHECK(data_size != 0U);

    mano_net_datagram_t decoded;

    MANO_REQUIRE(mano_net_wire_decode(datagram, data_size, &decoded) ==
                 MANO_OK);
    MANO_CHECK(decoded.cmd == MANO_NET_CMD_DATA);
    MANO_CHECK_EQ_UINT(0U, decoded.channel);
    MANO_CHECK_EQ_UINT(7U, decoded.seq);
    MANO_CHECK_EQ_UINT(TEST_TYPE, decoded.type);
    MANO_CHECK_EQ_UINT(2U, decoded.frag_index);
    MANO_CHECK_EQ_UINT(5U, decoded.frag_count);
    MANO_CHECK_EQ_UINT(4321U, decoded.total_size);
    MANO_CHECK_EQ_UINT(0U, decoded.size);

    const size_t ack_size =
        mano_net_wire_ack(datagram, sizeof(datagram), 0U, 9U, 0xDEADBEEFULL);

    MANO_REQUIRE(mano_net_wire_decode(datagram, ack_size, &decoded) == MANO_OK);
    MANO_CHECK(decoded.cmd == MANO_NET_CMD_ACK);
    MANO_CHECK_EQ_UINT(9U, decoded.seq);
    MANO_CHECK_EQ_UINT(0xDEADBEEFULL, decoded.ack_bits);

    const size_t ping_size = mano_net_wire_command(datagram, sizeof(datagram),
                                                   MANO_NET_CMD_PING, 1U);

    MANO_REQUIRE(mano_net_wire_decode(datagram, ping_size, &decoded) ==
                 MANO_OK);
    MANO_CHECK(decoded.cmd == MANO_NET_CMD_PING);
    MANO_CHECK_EQ_UINT(1U, decoded.channel);

    // Anything below the base header and foreign protocols are rejected, so a
    // stray datagram can never be mistaken for game traffic.
    MANO_CHECK(mano_net_wire_decode(datagram, 3U, &decoded) == MANO_ERR_PARSE);
    datagram[0] = MANO_NET_PROTOCOL_ID + 1U;
    MANO_CHECK(mano_net_wire_decode(datagram, ping_size, &decoded) ==
               MANO_ERR_PARSE);
}

void mano_tests_net_fragment_reassembly(void) {
    // One message far past the fragment size, one just past it and one tiny
    // one, so every fragment position — middle, tail and single — is walked.
    enum {
        FIRST_SIZE = 5U * 1024U + 123U,
        SECOND_SIZE = 1300U,
        THIRD_SIZE = 7U
    };

    mano_net_outbox_t outbox;
    mano_net_outbox_init(&outbox);

    uint8_t first[FIRST_SIZE];
    uint8_t second[SECOND_SIZE];
    uint8_t third[THIRD_SIZE];

    for (size_t index = 0U; index < FIRST_SIZE; ++index) {
        first[index] = (uint8_t)(index & 0xFFU);
    }

    memset(second, 0xABU, sizeof(second));
    memset(third, 0x5CU, sizeof(third));

    MANO_REQUIRE(mano_net_outbox_send(&outbox, TEST_TYPE, first,
                                      sizeof(first)) == MANO_OK);
    MANO_REQUIRE(mano_net_outbox_send(&outbox, 77U, second, sizeof(second)) ==
                 MANO_OK);
    MANO_REQUIRE(mano_net_outbox_send(&outbox, 78U, third, sizeof(third)) ==
                 MANO_OK);

    wire_sink_t sink = sink_new();
    mano_net_outbox_pump(&outbox, 1000U, 0U, sink_emit, &sink);

    MANO_CHECK(sink.count > 0U);

    mano_net_inbox_t inbox;
    mano_net_inbox_init(&inbox);

    deliver_sink_t delivered = {0};
    sink_into_inbox(&sink, &inbox, true, 1000U, &delivered);

    MANO_CHECK_EQ_UINT(3U, delivered.count);
    MANO_CHECK_EQ_UINT(sizeof(first) + sizeof(second) + sizeof(third),
                       delivered.joined_size);
    MANO_CHECK(memcmp(delivered.joined, first, sizeof(first)) == 0);
    MANO_CHECK(
        memcmp(delivered.joined + sizeof(first), second, sizeof(second)) == 0);
    MANO_CHECK(memcmp(delivered.joined + sizeof(first) + sizeof(second), third,
                      sizeof(third)) == 0);

    // Everything the sender put on the wire was acked by the receiver's
    // cursor, so the window is free again.
    uint32_t cum_seq = 0U;
    uint64_t ack_bits = 0ULL;
    mano_net_inbox_ack_state(&inbox, &cum_seq, &ack_bits);
    mano_net_outbox_on_ack(&outbox, cum_seq, ack_bits, 1100U);

    MANO_CHECK_EQ_UINT(0U, outbox.count);
    MANO_CHECK_EQ_UINT(0U, outbox.sent_bytes);

    sink_free(&sink);
    deliver_sink_free(&delivered);
    mano_net_inbox_clear(&inbox);
    mano_net_outbox_clear(&outbox);
}

void mano_tests_net_retransmit(void) {
    enum { MESSAGE_SIZE = 3000U };

    mano_net_outbox_t outbox;
    mano_net_outbox_init(&outbox);

    uint8_t payload[MESSAGE_SIZE];

    for (size_t index = 0U; index < MESSAGE_SIZE; ++index) {
        payload[index] = (uint8_t)(index * 7U + 3U);
    }

    MANO_REQUIRE(mano_net_outbox_send(&outbox, TEST_TYPE, payload,
                                      sizeof(payload)) == MANO_OK);

    // Fragment 1 (the middle one) is lost; the receiver therefore holds only
    // the fragments around the gap and no message completes.
    wire_sink_t wire = {.drop_index = 1U};

    mano_net_outbox_pump(&outbox, 1000U, 0U, sink_emit, &wire);

    mano_net_inbox_t inbox;
    mano_net_inbox_init(&inbox);
    deliver_sink_t delivered = {0};
    sink_into_inbox(&wire, &inbox, true, 1000U, &delivered);

    MANO_CHECK_EQ_UINT(0U, delivered.count);

    // The receiver answers with its acknowledgment state; nothing is
    // retransmitted before the delay expires.
    uint32_t cum_seq = 0U;
    uint64_t ack_bits = 0ULL;
    mano_net_inbox_ack_state(&inbox, &cum_seq, &ack_bits);
    mano_net_outbox_on_ack(&outbox, cum_seq, ack_bits, 1000U);

    wire_sink_t quiet = sink_new();
    mano_net_outbox_pump(&outbox, 1100U, 0U, sink_emit, &quiet);
    MANO_CHECK_EQ_UINT(0U, quiet.count);

    // Past the retransmit delay (twice the round-trip estimate plus the
    // jitter floor) the missing fragment goes out again, and the receiver
    // reassembles the message from the buffered pieces around it.
    wire_sink_t retry = sink_new();
    mano_net_outbox_pump(&outbox, 1600U, 0U, sink_emit, &retry);

    MANO_CHECK_EQ_UINT(1U, retry.count);

    sink_into_inbox(&retry, &inbox, true, 1300U, &delivered);

    MANO_CHECK_EQ_UINT(1U, delivered.count);
    MANO_CHECK_EQ_UINT(MESSAGE_SIZE, delivered.joined_size);
    MANO_CHECK(memcmp(delivered.joined, payload, MESSAGE_SIZE) == 0);

    // A retransmitted fragment that already arrived is a duplicate, not a
    // second delivery.
    sink_into_inbox(&retry, &inbox, true, 1310U, &delivered);
    MANO_CHECK_EQ_UINT(1U, delivered.count);

    sink_free(&wire);
    sink_free(&quiet);
    sink_free(&retry);
    deliver_sink_free(&delivered);
    mano_net_inbox_clear(&inbox);
    mano_net_outbox_clear(&outbox);
}

void mano_tests_net_out_of_order(void) {
    enum { MESSAGE_SIZE = 4U * MANO_NET_FRAGMENT_SIZE };

    mano_net_outbox_t outbox;
    mano_net_outbox_init(&outbox);

    uint8_t payload[MESSAGE_SIZE];

    for (size_t index = 0U; index < MESSAGE_SIZE; ++index) {
        payload[index] = (uint8_t)(index + 11U);
    }

    MANO_REQUIRE(mano_net_outbox_send(&outbox, TEST_TYPE, payload,
                                      sizeof(payload)) == MANO_OK);

    wire_sink_t sink = sink_new();
    mano_net_outbox_pump(&outbox, 500U, 0U, sink_emit, &sink);

    // The four fragments arrive reversed, so every one but the first is
    // buffered until the gap before it closes.
    mano_net_inbox_t inbox;
    mano_net_inbox_init(&inbox);
    deliver_sink_t delivered = {0};

    for (size_t index = sink.count; index > 0U; --index) {
        mano_net_datagram_t datagram;

        MANO_REQUIRE(mano_net_wire_decode(sink.datagrams[index - 1U],
                                          sink.sizes[index - 1U],
                                          &datagram) == MANO_OK);

        mano_net_inbox_receive(&inbox, true, datagram.seq, datagram.type,
                               datagram.frag_index, datagram.frag_count,
                               datagram.total_size, datagram.payload,
                               datagram.size, 500U, sink_deliver, &delivered);
    }

    MANO_CHECK_EQ_UINT(1U, delivered.count);
    MANO_CHECK(memcmp(delivered.joined, payload, MESSAGE_SIZE) == 0);

    // The receiver reports the buffered fragments so the sender can free
    // them; nothing is retransmitted for an out-of-order burst.
    uint32_t cum_seq = 0U;
    uint64_t ack_bits = 0ULL;
    mano_net_inbox_ack_state(&inbox, &cum_seq, &ack_bits);
    mano_net_outbox_on_ack(&outbox, cum_seq, ack_bits, 600U);

    MANO_CHECK_EQ_UINT(0U, outbox.count);

    sink_free(&sink);
    deliver_sink_free(&delivered);
    mano_net_inbox_clear(&inbox);
    mano_net_outbox_clear(&outbox);
}

void mano_tests_net_backpressure(void) {
    // A message larger than the reliable window cannot leave in one pump: the
    // pump admits fragments until the window is full and holds the rest.
    enum { LARGE_SIZE = MANO_NET_WINDOW_BYTES + 3000U };

    mano_net_outbox_t outbox;
    mano_net_outbox_init(&outbox);

    uint8_t payload[64];
    memset(payload, 1U, sizeof(payload));

    MANO_REQUIRE(mano_net_outbox_send(&outbox, TEST_TYPE, payload,
                                      sizeof(payload)) == MANO_OK);

    wire_sink_t sink = sink_new();
    mano_net_outbox_pump(&outbox, 100U, 0U, sink_emit, &sink);

    MANO_CHECK_EQ_UINT(sizeof(payload), outbox.sent_bytes);
    MANO_CHECK_EQ_UINT(sizeof(payload),
                       mano_net_outbox_pending_bytes(&outbox, 1000U));

    // A window-plus message queues behind the small one; the pump fills the
    // remaining window and stops with fragments still waiting.
    uint8_t *large = malloc(LARGE_SIZE);

    MANO_REQUIRE(large != NULL);
    memset(large, 2U, LARGE_SIZE);
    MANO_REQUIRE(mano_net_outbox_send(&outbox, TEST_TYPE, large, LARGE_SIZE) ==
                 MANO_OK);

    mano_net_outbox_pump(&outbox, 100U, 0U, sink_emit, &sink);

    const size_t filled = outbox.sent_bytes;

    MANO_CHECK(filled > sizeof(payload));
    MANO_CHECK(filled <= MANO_NET_WINDOW_BYTES);
    MANO_CHECK(outbox.count > 0U);

    // Acking the small fragment frees its bytes, but the window stays filled
    // by the large message, so nothing more can leave.
    mano_net_outbox_on_ack(&outbox, 1U, 0ULL, 200U);

    const size_t after_small_ack = filled - sizeof(payload);

    MANO_CHECK_EQ_UINT(after_small_ack, outbox.sent_bytes);

    mano_net_outbox_pump(&outbox, 200U, 0U, sink_emit, &sink);
    MANO_CHECK_EQ_UINT(after_small_ack, outbox.sent_bytes);

    // Acking every fragment drains the window completely.
    mano_net_outbox_on_ack(&outbox, 1U + (uint32_t)LARGE_SIZE, 0ULL, 300U);
    MANO_CHECK_EQ_UINT(0U, outbox.count);
    MANO_CHECK_EQ_UINT(0U, outbox.sent_bytes);

    sink_free(&sink);
    free(large);
    mano_net_outbox_clear(&outbox);
}

void mano_tests_net_unreliable(void) {
    // Lossy traffic is delivered only when every fragment arrives; a message
    // that fits one datagram needs no reassembly at all.
    mano_net_inbox_t inbox;
    mano_net_inbox_init(&inbox);

    uint8_t payload[64];
    memset(payload, 9U, sizeof(payload));

    uint8_t datagram[MANO_NET_BASE_HEADER_SIZE + MANO_NET_DATA_HEADER_EXTRA +
                     sizeof(payload)];

    const size_t size = mano_net_wire_data(datagram, sizeof(datagram), 1U, 5U,
                                           TEST_TYPE, 0U, 1U, sizeof(payload));

    memcpy(datagram + size, payload, sizeof(payload));
    MANO_CHECK(size != 0U);

    mano_net_datagram_t decoded;

    MANO_REQUIRE(mano_net_wire_decode(datagram, size + sizeof(payload),
                                      &decoded) == MANO_OK);

    deliver_sink_t delivered = {0};
    mano_net_inbox_receive(&inbox, false, decoded.seq, decoded.type,
                           decoded.frag_index, decoded.frag_count,
                           decoded.total_size, decoded.payload, decoded.size,
                           100U, sink_deliver, &delivered);

    MANO_CHECK_EQ_UINT(1U, delivered.count);
    MANO_CHECK_EQ_UINT(TEST_TYPE, delivered.types[0]);
    MANO_CHECK(memcmp(delivered.joined, payload, sizeof(payload)) == 0);

    // A multi-fragment lossy message whose tail is lost never delivers, and
    // its reassembly is dropped once the ttl passes.
    mano_net_outbox_t outbox;
    mano_net_outbox_init(&outbox);

    uint8_t big[2U * MANO_NET_FRAGMENT_SIZE + 10U];
    memset(big, 4U, sizeof(big));
    MANO_REQUIRE(mano_net_outbox_send(&outbox, 43U, big, sizeof(big)) ==
                 MANO_OK);

    wire_sink_t sink = sink_new();
    mano_net_outbox_pump(&outbox, 100U, 0U, sink_emit, &sink);

    deliver_sink_t partial = {0};

    for (size_t index = 0U; index + 1U < sink.count; ++index) {
        mano_net_datagram_t decoded_fragment;

        MANO_REQUIRE(mano_net_wire_decode(sink.datagrams[index],
                                          sink.sizes[index],
                                          &decoded_fragment) == MANO_OK);

        mano_net_inbox_receive(
            &inbox, false, decoded_fragment.seq, decoded_fragment.type,
            decoded_fragment.frag_index, decoded_fragment.frag_count,
            decoded_fragment.total_size, decoded_fragment.payload,
            decoded_fragment.size, 100U, sink_deliver, &partial);
    }

    MANO_CHECK_EQ_UINT(0U, partial.count);

    // A long silence drops the unfinished reassembly instead of leaking it.
    mano_net_datagram_t decoded_fragment;

    MANO_REQUIRE(mano_net_wire_decode(sink.datagrams[0], sink.sizes[0],
                                      &decoded_fragment) == MANO_OK);

    mano_net_inbox_receive(
        &inbox, false, decoded_fragment.seq, decoded_fragment.type,
        decoded_fragment.frag_index, decoded_fragment.frag_count,
        decoded_fragment.total_size, decoded_fragment.payload,
        decoded_fragment.size, 100U + MANO_NET_UNRELIABLE_TTL_MS + 1U,
        sink_deliver, &partial);

    MANO_CHECK_EQ_UINT(0U, partial.count);

    sink_free(&sink);
    deliver_sink_free(&delivered);
    deliver_sink_free(&partial);
    mano_net_inbox_clear(&inbox);
    mano_net_outbox_clear(&outbox);
}
