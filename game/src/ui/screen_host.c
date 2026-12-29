#include "manotete/game/ui/screen_host.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"

struct mano_screen_host {
    mano_game_t *owner;
    mano_text_list_t transition_assets;

    /// Last resolved absolute path; borrowed by `resolve_asset_path` until
    /// another relative path is asked for.
    char *resolved;

    size_t resolved_relative_size;
};

static bool is_absolute_path(const char *path, size_t size) {
    if (size == 0U) {
        return false;
    }

    if (path[0] == '/' || path[0] == '\\') {
        return true;
    }

    return size >= 2U && path[1] == ':';
}

mano_screen_host_t *mano_screen_host_create(mano_game_t *owner) {
    mano_screen_host_t *host = malloc(sizeof(*host));

    if (host == NULL) {
        return NULL;
    }

    host->owner = owner;
    mano_text_list_init(&host->transition_assets);
    host->resolved = NULL;
    host->resolved_relative_size = 0U;
    return host;
}

void mano_screen_host_destroy(mano_screen_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_text_list_destroy(&host->transition_assets);
    free(host->resolved);
    free(host);
}

mano_game_t *mano_screen_host_owner(const mano_screen_host_t *host) {
    return host->owner;
}

mano_text_list_t *mano_screen_host_transition_assets(mano_screen_host_t *host) {
    return &host->transition_assets;
}

mano_text_result_t
mano_screen_host_screen_asset_path(const mano_screen_host_t *host,
                                   const char *path, size_t path_size) {
    if (path == NULL || path_size == 0U) {
        return (mano_text_result_t){.status = MANO_ERR_INVALID, .text = NULL};
    }

    if (is_absolute_path(path, path_size)) {
        char *copy = malloc(path_size + 1U);

        if (copy == NULL) {
            return (mano_text_result_t){.status = MANO_ERR_ALLOC, .text = NULL};
        }

        memcpy(copy, path, path_size);
        copy[path_size] = '\0';
        return (mano_text_result_t){.status = MANO_OK, .text = copy};
    }

    return mano_game_absolute_path(host->owner, path);
}

const char *mano_screen_host_resolve_asset_path(const mano_screen_host_t *host,
                                                const char *relative,
                                                size_t relative_size) {
    mano_screen_host_t *mutable_host = (mano_screen_host_t *)host;

    if (relative == NULL || relative_size == 0U) {
        return "";
    }

    if (mutable_host->resolved != NULL &&
        mutable_host->resolved_relative_size == relative_size &&
        memcmp(mutable_host->resolved, relative, relative_size) == 0) {
        return mutable_host->resolved;
    }

    const mano_text_result_t resolved =
        mano_screen_host_screen_asset_path(host, relative, relative_size);

    if (resolved.status != MANO_OK || resolved.text == NULL) {
        return "";
    }

    free(mutable_host->resolved);
    mutable_host->resolved = resolved.text;
    mutable_host->resolved_relative_size = relative_size;
    return mutable_host->resolved;
}

void mano_screen_host_show_error(const mano_screen_host_t *host,
                                 const char *title, size_t title_size,
                                 const char *message, size_t message_size) {
    mano_game_show_error(host->owner, title, title_size, message, message_size);
}
