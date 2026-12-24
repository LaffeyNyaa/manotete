#ifndef MANOTETE_APPS_ANDROID_ASSET_EXTRACTOR_H
#define MANOTETE_APPS_ANDROID_ASSET_EXTRACTOR_H

#include <memory>
#include <string_view>

namespace manotete::apps {
/// Unpacks the APK's assets into private storage because the engine reads plain
/// files while only SDL can read APK assets.
class android_asset_extractor {
  public:
    android_asset_extractor();
    ~android_asset_extractor();
    android_asset_extractor(const android_asset_extractor &) = delete;

    android_asset_extractor &
    operator=(const android_asset_extractor &) = delete;

    android_asset_extractor(android_asset_extractor &&) = delete;
    android_asset_extractor &operator=(android_asset_extractor &&) = delete;

    /// Copies the listed assets unless the stored marker already matches
    /// `version`; a missing or failed copy leaves the marker untouched.
    /// @param version Build version stored in `assets.version`.
    /// @throws std::exception when a path string or the asset list allocates
    ///         or when writing the marker fails.
    void extract(std::string_view version);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::apps

#endif // MANOTETE_APPS_ANDROID_ASSET_EXTRACTOR_H
