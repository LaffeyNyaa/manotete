#ifndef MANO_GAME_NET_SERVER_BROWSER_H
#define MANO_GAME_NET_SERVER_BROWSER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/core/settings_types.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/server_browser_types.h"

/// Probes saved join servers with lightweight query messages, keeping each
/// server's last answer for the join list to draw.
typedef struct mano_server_browser mano_server_browser_t;

mano_server_browser_t *mano_server_browser_create(void);
void mano_server_browser_destroy(mano_server_browser_t *browser);

/// Replaces the probed set with `addresses`, keeping answers for addresses that
/// stay so a refresh never blanks or reorders the list.
void mano_server_browser_refresh(mano_server_browser_t *browser,
                                 const char *const *addresses, size_t count);

/// Advances outstanding probes, sending at most a few per frame.
void mano_server_browser_update(mano_server_browser_t *browser);

/// Stops every outstanding probe, keeping answers already learned.
void mano_server_browser_cancel(mano_server_browser_t *browser);

bool mano_server_browser_active(const mano_server_browser_t *browser);

/// @return Borrowed latest status for `address`, or NULL.
const mano_server_probe_status_t *
mano_server_browser_status(const mano_server_browser_t *browser,
                           const char *address, size_t address_size);

/// Orders rows by latency ascending, then incompatible, then unreachable,
/// preserving insertion order inside each group.
/// @return malloc'ed array of indices into `rows`; caller frees.
size_t *mano_rank_server_rows(const mano_server_rank_t *rows, size_t count,
                              size_t *out_count);

/// Menu-ordered display indices for the saved server list `settings` holds.
/// @return malloc'ed array of indices; caller frees.
size_t *mano_server_display_order(const void *settings, size_t *out_count);

/// @return malloc'ed fallback label for saved server `index`, caller frees.
char *mano_server_default_name(const void *settings, size_t index);

#endif // MANO_GAME_NET_SERVER_BROWSER_H
