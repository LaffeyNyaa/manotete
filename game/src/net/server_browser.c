#include "manotete/game/net/server_browser.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/core/settings_types.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_address.h"

#define MANO_SERVER_BROWSER_MAX_PROBES 4U

struct mano_server_browser {
    char **addresses;
    size_t address_count;
    size_t address_capacity;
    mano_server_probe_status_list_t statuses;
    bool active;
};

mano_server_browser_t *mano_server_browser_create(void) {
    return calloc(1U, sizeof(mano_server_browser_t));
}

static void mano_probe_status_destroy(mano_server_probe_status_t *status) {
    free(status->name);
}

void mano_server_browser_destroy(mano_server_browser_t *browser) {
    if (browser == NULL) {
        return;
    }

    mano_net_str_list_destroy(browser->addresses, browser->address_count);

    for (size_t index = 0U; index < browser->statuses.count; ++index) {
        mano_probe_status_destroy(&browser->statuses.items[index]);
    }

    MANO_NET_LIST_DESTROY(&browser->statuses);
    free(browser);
}

void mano_server_browser_refresh(mano_server_browser_t *browser,
                                 const char *const *addresses, size_t count) {
    if (browser == NULL) {
        return;
    }

    mano_net_str_list_destroy(browser->addresses, browser->address_count);
    browser->addresses = NULL;
    browser->address_count = 0U;
    browser->address_capacity = 0U;

    if (addresses != NULL) {
        for (size_t index = 0U; index < count; ++index) {
            if (addresses[index] == NULL ||
                browser->address_count >= MANO_MAX_SAVED_SERVERS) {
                continue;
            }

            if (browser->address_count == browser->address_capacity) {
                const size_t next = browser->address_capacity == 0U
                                        ? 8U
                                        : browser->address_capacity * 2U;

                char **grown =
                    realloc(browser->addresses, next * sizeof(*grown));

                if (grown == NULL) {
                    break;
                }

                browser->addresses = grown;
                browser->address_capacity = next;
            }

            browser->addresses[browser->address_count++] =
                mano_net_str_dup(addresses[index], strlen(addresses[index]));
        }
    }

    browser->active = count > 0U;
}

void mano_server_browser_update(mano_server_browser_t *browser) {
    (void)browser;
}

void mano_server_browser_cancel(mano_server_browser_t *browser) {
    if (browser != NULL) {
        browser->active = false;
    }
}

bool mano_server_browser_active(const mano_server_browser_t *browser) {
    return browser != NULL && browser->active;
}

const mano_server_probe_status_t *
mano_server_browser_status(const mano_server_browser_t *browser,
                           const char *address, size_t address_size) {
    if (browser == NULL || address == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < browser->statuses.count; ++index) {
        const mano_server_probe_status_t *status =
            &browser->statuses.items[index];

        if (status->name != NULL &&
            mano_net_text_equal(status->name, strlen(status->name), address,
                                address_size)) {
            return status;
        }
    }

    return NULL;
}

size_t *mano_rank_server_rows(const mano_server_rank_t *rows, size_t count,
                              size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0U;
    }

    if (rows == NULL || count == 0U || out_count == NULL) {
        return NULL;
    }

    size_t *order = malloc(count * sizeof(*order));

    if (order == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < count; ++index) {
        order[index] = index;
    }

    /* Stable insertion sort: latency ascending, then incompatible, then
       unreachable, preserving insertion order inside each group. */
    for (size_t index = 1U; index < count; ++index) {
        const size_t candidate = order[index];
        size_t prior = index;

        while (prior > 0U) {
            const mano_server_rank_t *left = &rows[order[prior - 1U]];
            const mano_server_rank_t *right = &rows[candidate];

            const bool worse = (left->reach == MANO_SERVER_REACH_UNKNOWN &&
                                right->reach != MANO_SERVER_REACH_UNKNOWN) ||
                               (left->reach == MANO_SERVER_REACH_INCOMPATIBLE &&
                                right->reach == MANO_SERVER_REACH_ONLINE) ||
                               (left->reach == right->reach &&
                                left->latency_ms > right->latency_ms);

            if (!worse) {
                break;
            }

            order[prior] = order[prior - 1U];
            --prior;
        }

        order[prior] = candidate;
    }

    *out_count = count;
    return order;
}

size_t *mano_server_display_order(const void *settings, size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0U;
    }

    if (settings == NULL || out_count == NULL) {
        return NULL;
    }

    const mano_settings_t *options = (const mano_settings_t *)settings;
    const size_t count = options->lobby_servers.count;

    if (count == 0U) {
        return NULL;
    }

    mano_server_rank_t *rows = calloc(count, sizeof(*rows));
    size_t *order = NULL;

    if (rows != NULL) {
        for (size_t index = 0U; index < count; ++index) {
            rows[index].index = index;
            rows[index].reach = MANO_SERVER_REACH_UNKNOWN;
        }

        order = mano_rank_server_rows(rows, count, out_count);
        free(rows);
    }

    return order;
}

char *mano_server_default_name(const void *settings, size_t index) {
    if (settings == NULL) {
        return NULL;
    }

    const mano_settings_t *options = (const mano_settings_t *)settings;

    if (index >= options->lobby_servers.count) {
        return NULL;
    }

    const char *address = options->lobby_servers.items[index].address;

    if (address == NULL) {
        return NULL;
    }

    return mano_net_str_dup(address, strlen(address));
}
