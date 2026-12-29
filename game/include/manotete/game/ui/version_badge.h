#ifndef MANO_GAME_UI_VERSION_BADGE_H
#define MANO_GAME_UI_VERSION_BADGE_H

#include <stddef.h>
#include <stdint.h>

/// The version badge is a product token in every language, so its prefix stays
/// untranslated; the badge is formatted once behind the version string it
/// shows.
typedef struct mano_version_badge mano_version_badge_t;

/// @return A new badge, or NULL on allocation failure.
mano_version_badge_t *mano_version_badge_create(void);

/// Releases `badge`; NULL is a no-op.
void mano_version_badge_destroy(mano_version_badge_t *badge);

/// @return The process-wide badge, created on first use.
mano_version_badge_t *mano_version_badge_instance(void);

/// @return The NUL-terminated badge text for `version`, borrowed from `badge`
/// until the next version changes; NULL on failure.
const char *mano_version_badge_text(mano_version_badge_t *badge,
                                    const char *version, size_t version_size);

#endif // MANO_GAME_UI_VERSION_BADGE_H
