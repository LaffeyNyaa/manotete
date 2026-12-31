#include "manotete/tools/embed/deflate.h"

#include <stdlib.h>
#include <string.h>

#define MANO_DEFLATE_WINDOW 32768U
#define MANO_DEFLATE_MIN_MATCH 3U
#define MANO_DEFLATE_MAX_MATCH 258U
#define MANO_DEFLATE_HASH_BITS 15U
#define MANO_DEFLATE_HASH_SIZE (1U << MANO_DEFLATE_HASH_BITS)
#define MANO_DEFLATE_EMPTY 0xFFFFFFFFU
#define MANO_DEFLATE_LENGTH_SYMBOLS 288U
#define MANO_DEFLATE_DISTANCE_SYMBOLS 30U
#define MANO_DEFLATE_CODE_LENGTH_SYMBOLS 19U

typedef struct mano_deflate_bit_writer {
    uint32_t bits;
    unsigned bit_count;
} mano_deflate_bit_writer_t;

typedef struct mano_deflate_bit_reader {
    const uint8_t *data;
    size_t size;
    size_t cursor;
    uint32_t bits;
    unsigned bit_count;
} mano_deflate_bit_reader_t;

// Canonical Huffman table built from per-symbol code lengths (RFC 1951
// section 3.2.2): symbols sorted by (length, symbol), decoded bit by bit.
typedef struct mano_deflate_huffman {
    uint16_t counts[16];
    uint16_t symbols[MANO_DEFLATE_LENGTH_SYMBOLS];
} mano_deflate_huffman_t;

static const unsigned MANO_DEFLATE_LENGTH_BASE[29] = {
    3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};

static const unsigned MANO_DEFLATE_LENGTH_EXTRA[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
    2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};

static const unsigned MANO_DEFLATE_DISTANCE_BASE[30] = {
    1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
    33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};

static const unsigned MANO_DEFLATE_DISTANCE_EXTRA[30] = {
    0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

// The code-length alphabet's own fixed order (RFC 1951 section 3.2.6).
static const unsigned MANO_DEFLATE_CODE_LENGTH_ORDER[19] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

// Fixed Huffman code lengths (RFC 1951 section 3.2.6), generated rather
// than spelled out so the 288-entry table cannot drift.
static void fixed_literal_lengths(uint8_t *lengths) {
    for (unsigned symbol = 0U; symbol < 288U; ++symbol) {
        lengths[symbol] = symbol < 256U ? (uint8_t)(symbol < 144U ? 8U : 9U)
                                        : (uint8_t)(symbol < 280U ? 7U : 8U);
    }
}

static void fixed_distance_lengths(uint8_t *lengths) {
    for (unsigned symbol = 0U; symbol < 30U; ++symbol) {
        lengths[symbol] = 5U;
    }
}

static mano_deflate_status_t grow(mano_deflate_buffer_t *buffer,
                                  size_t needed) {
    if (needed <= buffer->capacity) {
        return MANO_DEFLATE_OK;
    }

    size_t capacity = buffer->capacity == 0U ? 1024U : buffer->capacity;

    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2U) {
            return MANO_DEFLATE_ALLOC;
        }

        capacity *= 2U;
    }

    uint8_t *grown = realloc(buffer->data, capacity);

    if (grown == NULL) {
        return MANO_DEFLATE_ALLOC;
    }

    buffer->data = grown;
    buffer->capacity = capacity;
    return MANO_DEFLATE_OK;
}

mano_deflate_status_t mano_deflate_buffer_init(mano_deflate_buffer_t *buffer) {
    buffer->data = NULL;
    buffer->size = 0U;
    buffer->capacity = 0U;
    return MANO_DEFLATE_OK;
}

void mano_deflate_buffer_free(mano_deflate_buffer_t *buffer) {
    free(buffer->data);
    buffer->data = NULL;
    buffer->size = 0U;
    buffer->capacity = 0U;
}

static mano_deflate_status_t buffer_put(mano_deflate_buffer_t *buffer,
                                        uint8_t byte) {
    const mano_deflate_status_t status = grow(buffer, buffer->size + 1U);

    if (status != MANO_DEFLATE_OK) {
        return status;
    }

    buffer->data[buffer->size++] = byte;
    return MANO_DEFLATE_OK;
}

mano_deflate_status_t
mano_deflate_buffer_append_byte(mano_deflate_buffer_t *buffer, uint8_t byte) {
    return buffer_put(buffer, byte);
}

mano_deflate_status_t
mano_deflate_buffer_append_text(mano_deflate_buffer_t *buffer,
                                const char *text) {
    for (const char *cursor = text; *cursor != '\0'; ++cursor) {
        if (buffer_put(buffer, (uint8_t)*cursor) != MANO_DEFLATE_OK) {
            return MANO_DEFLATE_ALLOC;
        }
    }

    return MANO_DEFLATE_OK;
}

// Everything in a DEFLATE stream packs LSB-first except Huffman codes, which
// pack MSB-first (RFC 1951 sections 3.1.1 and 3.2.6). The writer keeps the
// partial byte outside the buffer and flushes it at the end of each block.
static void writer_append(mano_deflate_bit_writer_t *writer,
                          mano_deflate_buffer_t *out, uint32_t value,
                          unsigned count) {
    for (unsigned index = 0U; index < count; ++index) {
        writer->bits |= ((value >> index) & 1U) << writer->bit_count;

        if (++writer->bit_count == 8U) {
            (void)buffer_put(out, (uint8_t)writer->bits);
            writer->bits = 0U;
            writer->bit_count = 0U;
        }
    }
}

static void writer_code(mano_deflate_bit_writer_t *writer,
                        mano_deflate_buffer_t *out, uint32_t code,
                        unsigned count) {
    for (unsigned index = 0U; index < count; ++index) {
        const unsigned bit = (unsigned)((code >> (count - 1U - index)) & 1U);
        writer->bits |= (uint32_t)bit << writer->bit_count;

        if (++writer->bit_count == 8U) {
            (void)buffer_put(out, (uint8_t)writer->bits);
            writer->bits = 0U;
            writer->bit_count = 0U;
        }
    }
}

static mano_deflate_status_t writer_flush(mano_deflate_bit_writer_t *writer,
                                          mano_deflate_buffer_t *out) {
    if (writer->bit_count == 0U) {
        return MANO_DEFLATE_OK;
    }

    const mano_deflate_status_t status = buffer_put(out, (uint8_t)writer->bits);

    writer->bits = 0U;
    writer->bit_count = 0U;
    return status;
}

static unsigned reader_take(mano_deflate_bit_reader_t *reader, unsigned count,
                            uint32_t *value) {
    while (reader->bit_count < count) {
        if (reader->cursor >= reader->size) {
            return 0U;
        }

        reader->bits |= (uint32_t)reader->data[reader->cursor++]
                        << reader->bit_count;

        reader->bit_count += 8U;
    }

    *value = reader->bits & ((1U << count) - 1U);
    reader->bits >>= count;
    reader->bit_count -= count;
    return 1U;
}

// Reject a malformed stream. Returns MANO_DEFLATE_CORRUPT so rejection
// sites read as a single expression.
static mano_deflate_status_t mano_why(const char *reason) {
    (void)reason;
    return MANO_DEFLATE_CORRUPT;
}

static int huffman_build(mano_deflate_huffman_t *table, const uint8_t *lengths,
                         unsigned count) {
    memset(table->counts, 0, sizeof(table->counts));

    for (unsigned symbol = 0U; symbol < count; ++symbol) {
        if (lengths[symbol] > 15U) {
            return 0;
        }

        table->counts[lengths[symbol]]++;
    }

    // Reject over-subscribed codes, the only length set a canonical decoder
    // cannot walk (RFC 1951 section 3.2.2).
    unsigned remaining = 1U;

    for (unsigned bits = 1U; bits <= 15U; ++bits) {
        remaining <<= 1U;

        if (table->counts[bits] > remaining) {
            return 0;
        }

        remaining -= table->counts[bits];
    }

    unsigned offset[16];
    unsigned cursor = 0U;

    for (unsigned bits = 1U; bits < 16U; ++bits) {
        offset[bits] = cursor;
        cursor += table->counts[bits];
    }

    for (unsigned symbol = 0U; symbol < count; ++symbol) {
        if (lengths[symbol] != 0U) {
            table->symbols[offset[lengths[symbol]]++] = (uint16_t)symbol;
        }
    }

    return 1;
}

static int huffman_decode(mano_deflate_bit_reader_t *reader,
                          const mano_deflate_huffman_t *table,
                          uint16_t *symbol) {
    unsigned code = 0U;
    unsigned first = 0U;
    unsigned index = 0U;

    for (unsigned bits = 1U; bits < 16U; ++bits) {
        uint32_t bit = 0U;

        if (!reader_take(reader, 1U, &bit)) {
            return 0;
        }

        code |= (unsigned)bit;
        const unsigned count = table->counts[bits];

        if (code - first < count) {
            *symbol = table->symbols[index + (code - first)];
            return 1;
        }

        index += count;
        first = (first + count) << 1U;
        code <<= 1U;
    }

    return 0;
}

static void canonical_codes(const uint8_t *lengths, unsigned count,
                            uint16_t *codes) {
    unsigned bl_count[16] = {0};
    unsigned next_code[16] = {0};

    for (unsigned symbol = 0U; symbol < count; ++symbol) {
        bl_count[lengths[symbol]]++;
    }

    bl_count[0] = 0U;

    unsigned code = 0U;

    for (unsigned bits = 1U; bits <= 15U; ++bits) {
        code = (code + bl_count[bits - 1U]) << 1U;
        next_code[bits] = code;
    }

    for (unsigned symbol = 0U; symbol < count; ++symbol) {
        if (lengths[symbol] != 0U) {
            codes[symbol] = (uint16_t)next_code[lengths[symbol]]++;
        }
    }
}

static unsigned reverse_bits(unsigned value, unsigned bits) {
    unsigned reversed = 0U;

    for (unsigned index = 0U; index < bits; ++index) {
        reversed |= ((value >> index) & 1U) << (bits - 1U - index);
    }

    return reversed;
}

static unsigned length_code(unsigned length) {
    for (unsigned index = 28U; index > 0U; --index) {
        if (length >= MANO_DEFLATE_LENGTH_BASE[index]) {
            return index;
        }
    }

    return 0U;
}

static unsigned distance_code(size_t distance) {
    for (unsigned index = 29U; index > 0U; --index) {
        if (distance >= MANO_DEFLATE_DISTANCE_BASE[index]) {
            return index;
        }
    }

    return 0U;
}

static unsigned hash_bytes(const uint8_t *data) {
    return ((data[0] << 10U) ^ (data[1] << 5U) ^ data[2]) &
           (MANO_DEFLATE_HASH_SIZE - 1U);
}

static unsigned match_length(const uint8_t *data, size_t size, size_t position,
                             size_t candidate) {
    const size_t limit = size - position < MANO_DEFLATE_MAX_MATCH
                             ? size - position
                             : MANO_DEFLATE_MAX_MATCH;

    size_t length = 0U;

    // Candidate positions may sit inside the current match, so the comparison
    // walks the buffer one byte at a time instead of memcmp.
    while (length < limit &&
           data[position + length] == data[candidate + length]) {
        ++length;
    }

    return (unsigned)length;
}

static void insert_position(const uint8_t *source, size_t position,
                            uint32_t *head, uint32_t *previous) {
    const unsigned hash = hash_bytes(source + position);
    previous[position] = head[hash];
    head[hash] = (uint32_t)position;
}

static int inflate_codes(mano_deflate_bit_reader_t *reader,
                         const mano_deflate_huffman_t *literal,
                         const mano_deflate_huffman_t *distance,
                         mano_deflate_buffer_t *out) {
    // Returns 1 on a finished block, 0 on a malformed stream and -1 on
    // allocation failure; the caller maps each outcome.
    for (;;) {
        uint16_t symbol = 0U;

        if (!huffman_decode(reader, literal, &symbol)) {
            return 0;
        }

        if (symbol < 256U) {
            if (buffer_put(out, (uint8_t)symbol) != MANO_DEFLATE_OK) {
                return -1;
            }

            continue;
        }

        if (symbol == 256U) {
            return 1;
        }

        const unsigned length_index = (unsigned)symbol - 257U;

        if (length_index >= 29U) {
            return 0;
        }

        uint32_t extra = 0U;
        size_t length = MANO_DEFLATE_LENGTH_BASE[length_index];

        if (MANO_DEFLATE_LENGTH_EXTRA[length_index] != 0U) {
            if (!reader_take(reader, MANO_DEFLATE_LENGTH_EXTRA[length_index],
                             &extra)) {
                return 0;
            }

            length += extra;
        }

        uint16_t distance_symbol = 0U;

        if (!huffman_decode(reader, distance, &distance_symbol)) {
            return 0;
        }

        if (distance_symbol >= 30U) {
            return 0;
        }

        size_t back = MANO_DEFLATE_DISTANCE_BASE[distance_symbol];

        if (MANO_DEFLATE_DISTANCE_EXTRA[distance_symbol] != 0U) {
            if (!reader_take(reader,
                             MANO_DEFLATE_DISTANCE_EXTRA[distance_symbol],
                             &extra)) {
                return 0;
            }

            back += extra;
        }

        if (back == 0U || back > out->size) {
            return 0;
        }

        if (grow(out, out->size + length) != MANO_DEFLATE_OK) {
            return -1;
        }

        // Overlapping copies go byte by byte: a match may reach into the
        // bytes it is producing, the run-length behaviour of LZ77.
        for (size_t index = 0U; index < length; ++index) {
            out->data[out->size] = out->data[out->size - back];
            ++out->size;
        }
    }
}

static int inflate_block_dynamic(mano_deflate_bit_reader_t *reader,
                                 mano_deflate_buffer_t *out) {
    uint32_t value = 0U;

    if (!reader_take(reader, 5U, &value)) {
        return 0;
    }

    const unsigned literal_count = (unsigned)value + 257U;

    if (!reader_take(reader, 5U, &value)) {
        return 0;
    }

    const unsigned distance_count = (unsigned)value + 1U;

    if (!reader_take(reader, 4U, &value)) {
        return 0;
    }

    const unsigned code_length_count = (unsigned)value + 4U;

    if (literal_count > 286U || distance_count > 30U) {
        return 0;
    }

    uint8_t code_lengths[MANO_DEFLATE_CODE_LENGTH_SYMBOLS] = {0};

    for (unsigned index = 0U; index < code_length_count; ++index) {
        if (!reader_take(reader, 3U, &value)) {
            return 0;
        }

        code_lengths[MANO_DEFLATE_CODE_LENGTH_ORDER[index]] = (uint8_t)value;
    }

    mano_deflate_huffman_t code_table;

    if (!huffman_build(&code_table, code_lengths,
                       MANO_DEFLATE_CODE_LENGTH_SYMBOLS)) {
        return 0;
    }

    uint8_t lengths[286U + 30U] = {0};
    const unsigned total = literal_count + distance_count;
    unsigned written = 0U;

    while (written < total) {
        uint16_t symbol = 0U;

        if (!huffman_decode(reader, &code_table, &symbol)) {
            return 0;
        }

        if (symbol < 16U) {
            lengths[written++] = (uint8_t)symbol;
            continue;
        }

        unsigned repeat = 0U;
        uint8_t fill = 0U;

        if (symbol == 16U) {
            if (written == 0U) {
                return 0;
            }

            fill = lengths[written - 1U];

            if (!reader_take(reader, 2U, &value)) {
                return 0;
            }

            repeat = 3U + (unsigned)value;
        } else if (symbol == 17U) {
            if (!reader_take(reader, 3U, &value)) {
                return 0;
            }

            repeat = 3U + (unsigned)value;
        } else if (symbol == 18U) {
            if (!reader_take(reader, 7U, &value)) {
                return 0;
            }

            repeat = 11U + (unsigned)value;
        } else {
            return 0;
        }

        if (written + repeat > total) {
            return 0;
        }

        for (unsigned index = 0U; index < repeat; ++index) {
            lengths[written++] = fill;
        }
    }

    mano_deflate_huffman_t literal;
    mano_deflate_huffman_t distance;

    if (!huffman_build(&literal, lengths, literal_count)) {
        return 0;
    }

    if (!huffman_build(&distance, lengths + literal_count, distance_count)) {
        return 0;
    }

    return inflate_codes(reader, &literal, &distance, out);
}

mano_deflate_status_t mano_deflate_compress(const uint8_t *source,
                                            size_t source_size,
                                            mano_deflate_buffer_t *out) {
    // Fixed-Huffman greedy LZ77 encoder: hash chains give the window search
    // and matches shorter than three bytes become literals.
    uint32_t *head = malloc(MANO_DEFLATE_HASH_SIZE * sizeof(uint32_t));

    uint32_t *previous =
        malloc((source_size == 0U ? 1U : source_size) * sizeof(uint32_t));

    if (head == NULL || (source_size != 0U && previous == NULL)) {
        free(head);
        free(previous);
        return MANO_DEFLATE_ALLOC;
    }

    for (unsigned index = 0U; index < MANO_DEFLATE_HASH_SIZE; ++index) {
        head[index] = MANO_DEFLATE_EMPTY;
    }

    uint16_t literal_codes[MANO_DEFLATE_LENGTH_SYMBOLS];
    uint16_t distance_codes[MANO_DEFLATE_DISTANCE_SYMBOLS];
    uint8_t literal_lengths[MANO_DEFLATE_LENGTH_SYMBOLS];
    uint8_t distance_lengths[MANO_DEFLATE_DISTANCE_SYMBOLS];

    fixed_literal_lengths(literal_lengths);
    fixed_distance_lengths(distance_lengths);

    canonical_codes(literal_lengths, MANO_DEFLATE_LENGTH_SYMBOLS,
                    literal_codes);

    canonical_codes(distance_lengths, MANO_DEFLATE_DISTANCE_SYMBOLS,
                    distance_codes);

    mano_deflate_bit_writer_t writer = {0U, 0U};

    // Block header: final block flag, fixed Huffman code type.
    writer_append(&writer, out, 1U, 1U);
    writer_append(&writer, out, 1U, 2U);

    size_t position = 0U;

    while (position < source_size) {
        size_t best_candidate = 0U;
        unsigned best_length = 0U;

        if (position + MANO_DEFLATE_MIN_MATCH <= source_size) {
            size_t candidate = head[hash_bytes(source + position)];

            const size_t window_start = position > MANO_DEFLATE_WINDOW
                                            ? position - MANO_DEFLATE_WINDOW
                                            : 0U;

            while (candidate != MANO_DEFLATE_EMPTY &&
                   candidate >= window_start) {
                const unsigned length =
                    match_length(source, source_size, position, candidate);

                if (length > best_length) {
                    best_length = length;
                    best_candidate = candidate;

                    if (length >= MANO_DEFLATE_MAX_MATCH) {
                        break;
                    }
                }

                candidate = previous[candidate];
            }
        }

        if (best_length >= MANO_DEFLATE_MIN_MATCH) {
            const unsigned length_index = length_code(best_length);
            const unsigned length_symbol = 257U + length_index;

            writer_code(&writer, out, literal_codes[length_symbol],
                        literal_lengths[length_symbol]);

            if (MANO_DEFLATE_LENGTH_EXTRA[length_index] != 0U) {
                writer_append(&writer, out,
                              best_length -
                                  MANO_DEFLATE_LENGTH_BASE[length_index],
                              MANO_DEFLATE_LENGTH_EXTRA[length_index]);
            }

            const unsigned distance_index =
                distance_code(position - best_candidate);

            writer_code(&writer, out, distance_codes[distance_index],
                        distance_lengths[distance_index]);

            if (MANO_DEFLATE_DISTANCE_EXTRA[distance_index] != 0U) {
                writer_append(&writer, out,
                              (unsigned)(position - best_candidate) -
                                  MANO_DEFLATE_DISTANCE_BASE[distance_index],
                              MANO_DEFLATE_DISTANCE_EXTRA[distance_index]);
            }

            for (unsigned offset = 0U; offset < best_length; ++offset) {
                if (position + offset + MANO_DEFLATE_MIN_MATCH <= source_size) {
                    insert_position(source, position + offset, head, previous);
                }
            }

            position += best_length;
        } else {
            const uint8_t byte = source[position];

            writer_code(&writer, out, literal_codes[byte],
                        literal_lengths[byte]);

            if (position + MANO_DEFLATE_MIN_MATCH <= source_size) {
                insert_position(source, position, head, previous);
            }

            ++position;
        }
    }

    // End-of-block symbol 256 closes the stream.
    writer_code(&writer, out, literal_codes[256U], literal_lengths[256U]);

    const mano_deflate_status_t status = writer_flush(&writer, out);

    free(head);
    free(previous);

    return status;
}

mano_deflate_status_t mano_deflate_decompress(const uint8_t *source,
                                              size_t source_size,
                                              mano_deflate_buffer_t *out) {
    mano_deflate_bit_reader_t reader = {source, source_size, 0U, 0U, 0U};

    for (;;) {
        uint32_t header = 0U;

        if (!reader_take(&reader, 3U, &header)) {
            return mano_why("header");
        }

        const unsigned final = header & 1U;
        const unsigned kind = (header >> 1U) & 3U;
        int result = 0;

        // Dispatched on the already-extracted kind with a switch: an if/else
        // chain here let MSVC 19.5x /O2 miscompile the inlined bit-reader
        // refill, testing stale bits for the stored-block decision.
        switch (kind) {
        case 0U:
            // Stored blocks restart on a byte boundary with the skipped
            // remainder dropped and an explicit length pair.
            reader.bits = 0U;
            reader.bit_count = 0U;

            uint32_t length = 0U;
            uint32_t inverse = 0U;

            if (!reader_take(&reader, 16U, &length) ||
                !reader_take(&reader, 16U, &inverse)) {
                return MANO_DEFLATE_CORRUPT;
            }

            if ((length ^ 0xFFFFU) != inverse) {
                return MANO_DEFLATE_CORRUPT;
            }

            for (uint32_t index = 0U; index < length; ++index) {
                uint32_t byte = 0U;

                if (!reader_take(&reader, 8U, &byte)) {
                    return MANO_DEFLATE_CORRUPT;
                }

                if (buffer_put(out, (uint8_t)byte) != MANO_DEFLATE_OK) {
                    return MANO_DEFLATE_ALLOC;
                }
            }

            result = 1;
            break;
        case 1U: {
            uint8_t literal_lengths[MANO_DEFLATE_LENGTH_SYMBOLS];
            uint8_t distance_lengths[MANO_DEFLATE_DISTANCE_SYMBOLS];
            mano_deflate_huffman_t literal;
            mano_deflate_huffman_t distance;

            fixed_literal_lengths(literal_lengths);
            fixed_distance_lengths(distance_lengths);

            if (!huffman_build(&literal, literal_lengths,
                               MANO_DEFLATE_LENGTH_SYMBOLS)) {
                return mano_why("build literal");
            }

            if (!huffman_build(&distance, distance_lengths,
                               MANO_DEFLATE_DISTANCE_SYMBOLS)) {
                return mano_why("build distance");
            }

            result = inflate_codes(&reader, &literal, &distance, out);
            break;
        }
        case 2U:
            result = inflate_block_dynamic(&reader, out);
            break;
        default:
            return MANO_DEFLATE_CORRUPT;
        }

        if (result == 0) {
            return MANO_DEFLATE_CORRUPT;
        }

        if (result < 0) {
            return MANO_DEFLATE_ALLOC;
        }

        if (final != 0U) {
            return MANO_DEFLATE_OK;
        }
    }
}
