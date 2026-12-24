#ifndef MANOTETE_ENGINE_UI_SPLASH_SCREEN_H
#define MANOTETE_ENGINE_UI_SPLASH_SCREEN_H

#include <cstdint>
#include <vector>

#include "manotete/engine/ui/context.h"

namespace manotete::engine::ui {
/// The one startup loading screen and its fade.
class splash_screen {
  public:
    /// Advances the fade toward `shown`; fading in is quicker than fading out
    /// so the panel never lingers opaque.
    static void advance_splash_fade(float &alpha, float delta_time, bool shown);

    /// Paints the startup loading screen: one panel whose title follows `phase`
    /// and whose bar reports the `progress` shared by both stages.
    static void draw_splash_screen(draw_list &draw, text_engine &text,
                                   const rect &viewport, float alpha,
                                   splash_phase phase, float progress);
};

/// The code points the loading screen prints, so the atlas bakes them before
/// the screen first draws them.
std::vector<std::uint32_t> splash_codepoints();
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SPLASH_SCREEN_H
