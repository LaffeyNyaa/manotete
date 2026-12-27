#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_H

#include <cstddef>
#include <string>
#include <string_view>

#include "manotete/engine/ui/frame.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::data {
struct map;
struct script_document;
struct script_line;
} // namespace manotete::game::data

namespace manotete::game::ui {
struct script_state;

using engine::ui::frame;

/// Drives what the stage shows while it is edited or previewed: it resolves the
/// target of the current frame, cross-fades to a changed scene, commits what is
/// on screen and advances the preview's typing and auto-advance.
class script_edit_stage_flow {
  public:
    /// Where a flat preview index lands in the script; a struct so the two out
    /// indices cannot be handed to each other's place.
    struct flat_place {
        std::size_t scene = 0;
        std::size_t line = 0;
    };

    /// What the stage should show this frame: the scene, line and map image.
    struct stage_target {
        std::size_t scene = 0;
        std::size_t line_index = 0;
        const data::script_line *line = nullptr;
        const std::string *image = nullptr;
    };

    /// Drives the auto-advance of the script preview once it may run.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state Mutable state updated during the call.
    /// @param map Map entity read or compared during the call.
    /// @param target Destination selected by the current layout or request.
    static void run_preview_flow(core::game &game, frame &frame,
                                 script_state &state, const data::map *map,
                                 const stage_target &target);

    /// Starts the cross-fade when the scene or background shown has changed.
    /// @param state Mutable state updated during the call.
    /// @param preview True while showing the preview rather than the committed
    /// state.
    /// @param target Destination selected by the current layout or request.
    /// @param background Borrowed UTF-8 text; must outlive the call.
    static void begin_stage_fade_if_changed(script_state &state, bool preview,
                                            const stage_target &target,
                                            std::string_view background);

    /// Advances the stage cross-fade one frame.
    /// @param state Mutable state updated during the call.
    /// @param dt Elapsed frame time in seconds.
    static void advance_stage_fade(script_state &state, float dt);

    /// @param state Mutable state updated during the call.
    /// @param preview True while showing the preview rather than the committed
    /// state.
    /// @param target Destination selected by the current layout or request.
    /// @param background Borrowed UTF-8 text; must outlive the call.
    static void commit_shown_stage(script_state &state, bool preview,
                                   const stage_target &target,
                                   std::string_view background);

    /// A new dialogue line restarts the scroll of its box.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state Mutable state updated during the call.
    /// @param fade_active True to enable fade active; false to leave it off.
    /// @param target Destination selected by the current layout or request.
    static void reset_dialogue_scroll(frame &frame, script_state &state,
                                      bool fade_active,
                                      const stage_target &target);

    /// Moves the target onto the preview cursor while a preview runs.
    /// @param script Script document being edited or exported.
    /// @param state Read-only state consulted for this frame.
    /// @param preview True while showing the preview rather than the committed
    /// state.
    /// @param target Destination selected by the current layout or request.
    static void sync_preview_target(const data::script_document &script,
                                    const script_state &state, bool preview,
                                    stage_target &target);

    /// A line of the script by its scene and line index.
    /// @param script Script document being edited or exported.
    /// @param scene Scene identifier selecting the displayed scene.
    /// @param line Zero-based line index.
    /// @return Borrowed result, or nullptr when none is available.
    static const data::script_line *line_at(const data::script_document &script,
                                            std::size_t scene,
                                            std::size_t line);

  private:
    /// Walks the fade in export frames instead of wall time.
    /// @param state Mutable state updated during the call.
    /// @param fading_in True to enable fading in; false to leave it off.
    static void advance_export_fade(script_state &state, bool fading_in);

    /// In export the typewriter runs on a frame budget instead of time.
    /// @param state Mutable state updated during the call.
    /// @param target Destination selected by the current layout or request.
    static void advance_preview_typing(script_state &state,
                                       const stage_target &target);

    /// The flat preview index as a scene and line index, without flattening the
    /// whole script every frame.
    /// @param script Script document being edited or exported.
    /// @param index Zero-based index into the surrounding list.
    /// @param place Scene card whose opacity and box are derived.
    /// @return True when the operation succeeded; false on refusal or failure.
    static bool flat_line_location(const data::script_document &script,
                                   std::size_t index, flat_place &place);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_H
