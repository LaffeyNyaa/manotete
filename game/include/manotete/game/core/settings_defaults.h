#ifndef MANO_GAME_CORE_SETTINGS_DEFAULTS_H
#define MANO_GAME_CORE_SETTINGS_DEFAULTS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/game/core/settings.h"

/// Names the setting a bad provider id came from and the id it falls back to.
typedef struct mano_settings_provider_reset {
    const char *field;
    const char *fallback;
} mano_settings_provider_reset_t;

/// Resets a provider id nobody serves to the fallback it came from.
/// @param provider Borrowed caller-owned id buffer, reset in place.
/// @param capacity Bytes available in `provider`.
/// @param allowed Borrowed provider ids this build serves.
/// @param allowed_count Number of entries in `allowed`.
/// @param reset Setting name and fallback for this id.
void mano_settings_reset_unknown_provider(const char *provider, size_t capacity,
                                          const char *const *allowed,
                                          size_t allowed_count,
                                          mano_settings_provider_reset_t reset);

/// Fills every online provider, model and bot field a fresh or loaded document
/// left empty, so a first launch and a partially written file agree.
void mano_settings_fill_online_defaults(mano_settings_t *target);

/// Fills an empty saved room name with the localized default room name and an
/// empty saved admin password with `MANO_DEFAULT_ADMIN_PASSWORD`; non-empty
/// saved values are kept.
void mano_settings_fill_lobby_defaults(mano_settings_t *target);

/// Reads one optional integer, keeping the current value when the key is
/// missing or its stored type moved.
void mano_settings_load_int(const mano_json_t *root, const char *key,
                            const int *target);

/// Reads one optional volume.
void mano_settings_load_float(const mano_json_t *root, const char *key,
                              const float *target);

/// Reads one optional switch.
void mano_settings_load_bool(const mano_json_t *root, const char *key,
                             const bool *target);

/// Reads one optional text field, keeping the current value when the key is
/// missing or its stored type moved.
void mano_settings_load_text(const mano_json_t *root, const char *key,
                             char **target);

/// Replaces the saved lobby roles with the ones the document lists, keeping
/// only entries that name a character.
void mano_settings_load_lobby_roles(const mano_json_t *root,
                                    mano_settings_t *target);

/// Replaces the saved server list with the ones the document lists, capped at
/// `MANO_LOBBY_SERVER_LIMIT` and keeping only entries that name an address.
void mano_settings_load_lobby_servers(const mano_json_t *root,
                                      mano_settings_t *target);

#endif // MANO_GAME_CORE_SETTINGS_DEFAULTS_H
