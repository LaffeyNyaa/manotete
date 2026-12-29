#ifndef MANO_APPS_ANDROID_ASSET_EXTRACTOR_H
#define MANO_APPS_ANDROID_ASSET_EXTRACTOR_H

#include <stddef.h>

/// Unpacks the APK's assets into private storage because the engine reads plain
/// files while only SDL can read APK assets.
typedef struct mano_android_asset_extractor mano_android_asset_extractor_t;

/// Creates the extractor; release it with
/// `mano_android_asset_extractor_destroy`.
/// @return The new handle, or NULL on allocation failure.
mano_android_asset_extractor_t *mano_android_asset_extractor_create(void);

/// Releases `extractor`; NULL is a no-op.
void mano_android_asset_extractor_destroy(
    mano_android_asset_extractor_t *extractor);

/// Copies the listed assets unless the stored marker already matches `version`;
/// a missing or failed copy leaves the marker untouched and logs the reason.
/// @param version Build version stored in `assets.version`.
/// @param version_size Byte count of `version`.
void mano_android_asset_extractor_extract(
    mano_android_asset_extractor_t *extractor, const char *version,
    size_t version_size);

#endif // MANO_APPS_ANDROID_ASSET_EXTRACTOR_H
