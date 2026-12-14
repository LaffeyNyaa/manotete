#ifndef MANOTETE_APPS_ANDROID_ASSETS_H
#define MANOTETE_APPS_ANDROID_ASSETS_H

#include <string_view>

namespace manotete::apps {
/** Unpacks the APK's assets into private storage because the engine reads plain
    files while only SDL can read APK assets. */
void extract_android_assets(std::string_view version);
} // namespace manotete::apps

#endif // MANOTETE_APPS_ANDROID_ASSETS_H
