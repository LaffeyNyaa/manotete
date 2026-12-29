#ifndef MANO_GAME_ASSETS_ONLINE_VOICE_REPORTER_H
#define MANO_GAME_ASSETS_ONLINE_VOICE_REPORTER_H

#include <stddef.h>

/// Writes the localized form of `reason` into the caller's error buffer and
/// does nothing when `error` is NULL or `capacity` is zero.
/// @param error Optional caller buffer receiving the localized reason.
/// @param capacity Bytes available in `error`.
/// @param reason NUL-terminated localization key naming the failure.
void mano_asset_online_voice_report_error(char *error, size_t capacity,
                                          const char *reason);

#endif // MANO_GAME_ASSETS_ONLINE_VOICE_REPORTER_H
