#include "manotete/game/net/server_address.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/net_collections.h"

static void trim(const char **begin, size_t *size) {
    while (*size != 0U && mano_utf8_ascii_space(**begin)) {
        ++(*begin);
        --(*size);
    }

    while (*size != 0U && mano_utf8_ascii_space((*begin)[*size - 1U])) {
        --(*size);
    }
}

static mano_status_t parse_port_text(const char *text, size_t size,
                                     uint16_t *out) {
    if (size == 0U || size > 5U) {
        return MANO_ERR_PARSE;
    }

    uint32_t value = 0U;

    for (size_t index = 0U; index < size; ++index) {
        if (text[index] < '0' || text[index] > '9') {
            return MANO_ERR_PARSE;
        }

        value = value * 10U + (uint32_t)(text[index] - '0');
    }

    if (value == 0U || value > 65535U) {
        return MANO_ERR_PARSE;
    }

    *out = (uint16_t)value;
    return MANO_OK;
}

mano_status_t mano_server_address_parse(const char *text, size_t size,
                                        char *out_host, size_t host_capacity,
                                        uint16_t *out_port) {
    if (text == NULL || out_host == NULL || host_capacity == 0U ||
        out_port == NULL) {
        return MANO_ERR_PARSE;
    }

    trim(&text, &size);

    if (size == 0U) {
        return MANO_ERR_PARSE;
    }

    size_t host_size = 0U;
    uint16_t port = MANO_DEFAULT_JOIN_PORT;

    if (text[0] == '[') {
        const char *close = memchr(text + 1U, ']', size - 1U);

        if (close == NULL) {
            return MANO_ERR_PARSE;
        }

        host_size = (size_t)(close - (text + 1U));
        const size_t rest = size - (size_t)(close - text) - 1U;

        if (rest != 0U) {
            if (text[(size_t)(close - text) + 1U] != ':' ||
                parse_port_text(text + (size_t)(close - text) + 2U, rest - 1U,
                                &port) != MANO_OK) {
                return MANO_ERR_PARSE;
            }
        }

        if (host_size == 0U || host_size + 1U > host_capacity) {
            return MANO_ERR_PARSE;
        }

        memcpy(out_host, text + 1U, host_size);
        out_host[host_size] = '\0';
        *out_port = port;
        return MANO_OK;
    }

    const char *colon = memchr(text, ':', size);

    if (colon != NULL) {
        const size_t rest = size - (size_t)(colon - text) - 1U;

        if (parse_port_text(colon + 1U, rest, &port) != MANO_OK) {
            return MANO_ERR_PARSE;
        }

        size = (size_t)(colon - text);
    }

    trim(&text, &size);

    if (size == 0U || size + 1U > host_capacity) {
        return MANO_ERR_PARSE;
    }

    memcpy(out_host, text, size);
    out_host[size] = '\0';
    *out_port = port;
    return MANO_OK;
}

mano_text_result_t mano_make_server_address(const char *host, size_t host_size,
                                            uint16_t port) {
    const bool ipv6 =
        host != NULL && host_size != 0U && memchr(host, ':', host_size) != NULL;

    char port_text[8];

    const int port_len =
        snprintf(port_text, sizeof(port_text), "%u", (unsigned)port);

    const size_t total =
        host_size + (ipv6 ? 2U : 0U) + 1U + (size_t)port_len + 1U;

    char *out = malloc(total);

    if (out == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    size_t used = 0U;

    if (ipv6) {
        out[used++] = '[';
    }

    if (host != NULL && host_size != 0U) {
        memcpy(out + used, host, host_size);
        used += host_size;
    }

    if (ipv6) {
        out[used++] = ']';
    }

    out[used++] = ':';
    memcpy(out + used, port_text, (size_t)port_len);
    used += (size_t)port_len;
    out[used] = '\0';
    return (mano_text_result_t){MANO_OK, out};
}

mano_text_result_t mano_server_address_canonical(const char *text,
                                                 size_t size) {
    char host[MANO_SERVER_ADDRESS_CAPACITY];
    uint16_t port = MANO_DEFAULT_JOIN_PORT;

    if (mano_server_address_parse(text, size, host, sizeof(host), &port) !=
        MANO_OK) {
        return (mano_text_result_t){MANO_ERR_INVALID, mano_net_str_dup("", 0U)};
    }

    return mano_make_server_address(host, strlen(host), port);
}
