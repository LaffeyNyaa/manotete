#ifndef MANOTETE_APPS_ANDROID_ASSETS_H
#define MANOTETE_APPS_ANDROID_ASSETS_H

namespace manotete::apps {
/** Unpacks the APK's assets into private storage because the engine reads plain
    files while only SDL can read APK assets. */
void extract_android_assets(const char *version);
} // namespace manotete::apps

#endif // MANOTETE_APPS_ANDROID_ASSETS_H
