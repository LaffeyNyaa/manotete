#ifndef MANOTETE_ENGINE_UI_CONTEXT_H
#define MANOTETE_ENGINE_UI_CONTEXT_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// Which startup stage the one loading screen reports, so its title names the
/// work still running while the bar spans every stage.
enum class splash_phase : std::uint8_t { Migrate, Shaders, Fonts };

/// Hosts the hand-written user interface on top of the shared GPU renderer: it
/// owns the frame input state, the glyph atlas and the draw list of the screen
/// that is currently shown.
class context {
  public:
    /// Throws std::runtime_error when the fonts cannot be loaded.
    explicit context(gpu::renderer &target);

    ~context();
    context(const context &) = delete;
    context &operator=(const context &) = delete;
    context(context &&) = delete;
    context &operator=(context &&) = delete;

    /// Queues one platform event for the next frame.
    void handle_event(const SDL_Event &event);

    /// Starts a frame: converts the pointer to dp, resets the per-frame input
    /// and prepares the draw list.
    void begin_frame(const dp_extent &logical, const pixel_extent &pixels,
                     float delta_time);

    /// Runs the queued popups and closes the frame.
    void end_frame();

    /// Uploads and draws the frame the screen produced.
    void render();

    /// The state every widget and screen draws into.
    frame_state &frame();

    /// Discards the widget state of the previous screen.
    void clear_widgets();

    [[nodiscard]] float scale() const;

    [[nodiscard]] int width() const;

    [[nodiscard]] int height() const;

    /// Drops the text layout cache, for example after a language change.
    void reset_text_cache();

    /// Sets the opacity of the screen cover; zero stops it blocking input.
    void set_cover(float alpha);

    [[nodiscard]] float cover() const;

    /// Draws the single startup loading screen and presents it: the title
    /// follows `phase` without a fade in between, `progress` is the combined
    /// fraction of both stages so the bar never restarts at the switch, and
    /// `done` starts the one fade-out. Returns true while the screen still has
    /// to stay up.
    bool splash_frame(const dp_extent &logical, const pixel_extent &pixels,
                      splash_phase phase, float progress, bool done);

    /// Compatibility overload for callers that still pass the logical and
    /// pixel extents as loose ints; forwards to the bundled form above.
    bool splash_frame(int width, int height, int pixel_width, int pixel_height,
                      splash_phase phase, float progress, bool done);

    /// Bakes the glyphs the loading screen prints, so it never bakes on
    /// demand.
    void begin_splash_text();

    /// Starts baking every other glyph the interface can print in the
    /// background.
    void begin_font_prebake();

    /// Packs finished glyphs into the atlas within the given budget, for a
    /// caller that is still on the loading screen.
    void advance_font_prebake(std::uint64_t budget_microseconds);

    /// Fraction of the queued glyphs already packed into the atlas, 0 to 1.
    [[nodiscard]] float font_prebake_progress() const;

    /// Whether queued glyphs are still being baked or packed.
    [[nodiscard]] bool font_prebake_pending() const;

    /// Whether the glyph queue just started was served entirely from the disk
    /// cache, so a caller whose shaders are cached too can skip the loading
    /// screen. Only meaningful right after begin_font_prebake.
    [[nodiscard]] bool font_prebake_cached() const;

    /// Leaves the cover opaque for the first game screen to fade in from.
    void finish_splash();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_CONTEXT_H
