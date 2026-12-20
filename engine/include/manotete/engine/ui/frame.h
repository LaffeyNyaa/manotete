#ifndef MANOTETE_ENGINE_UI_FRAME_H
#define MANOTETE_ENGINE_UI_FRAME_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
class text_engine;

struct key_event {
    std::uint32_t keycode = 0;
    std::uint16_t modifiers = 0;
    bool repeat = false;
};

/// One state of a multi-line text area kept for undo: snapshots are stored
/// instead of inverse edits because an edit can replace an arbitrary range,
/// and their bounded count keeps the memory flat.
struct text_edit_snapshot {
    std::string text;
    std::size_t caret = 0;
    std::size_t anchor = 0;
};

/// State a widget keeps between frames, such as its hover animation or the
/// caret of a text field.
struct widget_state {
    float hover = 0.0F;
    float press = 0.0F;

    /// Blends a widget's idle look into its selected or checked look, so a
    /// tab, a list row or a checkbox glides between the two color sets instead
    /// of switching hard on the frame the flag flips.
    float select = 0.0F;

    /// Where a tab strip's underline indicator paints. Position and width both
    /// ease toward the selected label, so a pick slides the bar instead of
    /// teleporting it; the flag records that the pair was seeded once, so the
    /// first frame lands on the goal rather than flying in from its edge.
    float indicator_x = 0.0F;

    float indicator_w = 0.0F;

    bool indicator_known = false;

    /// Eased shares of the scrollbar thumb's hover and drag tints; the painted
    /// color interpolates through them instead of snapping.
    float bar_hover = 0.0F;

    float bar_drag = 0.0F;

    /// Blends the disabled colors into the enabled ones when a control becomes
    /// usable.
    float enabled = 1.0F;

    bool enabled_known = false;
    float focus = 0.0F;
    float reveal = 0.0F;

    /// The eased opacity the caret is painted with: it breathes while the field
    /// sits idle, restarts fully visible on input or a click, and fades out
    /// after the focus moves away.
    float caret_opacity = 0.0F;

    /// Position in the breathing blink, so the animation continues instead of
    /// restarting on every frame the field keeps the focus.
    float caret_phase = 0.0F;

    /// Whether the previous frame was focused, which tells a fresh focus from a
    /// continuing one so the blink restarts at full opacity.
    bool caret_focused = false;

    /// Counts down after a press on a text field, so a second press inside the
    /// window is a double click that selects a word.
    float click_timer = 0.0F;

    /// Where the pointer went down; extending a selection waits until the
    /// pointer really moves.
    point press_position{};

    /// The text the undo history below belongs to, refreshed only when the
    /// area itself edits the buffer; an idle frame neither compares nor copies
    /// it. Undo validates the snapshot lazily when the screen swapped the text.
    std::string history_text;

    bool history_text_valid = false;

    /// Past states of the text area that undo replays; the editor bounds their
    /// count so the memory stays flat.
    std::vector<text_edit_snapshot> undo;

    /// States redo replays after an undo, cleared once a new edit lands.
    std::vector<text_edit_snapshot> redo;

    float scroll = 0.0F;

    /// The bullet string a password field paints, rebuilt only when the code
    /// point count of its text changes.
    std::string mask;

    std::size_t mask_codepoints = static_cast<std::size_t>(-1);

    /// The eased offset the dropdown panel paints, while `scroll` stays the
    /// wheel target, so a wheel step glides there instead of jumping.
    float scroll_shown = 0.0F;

    /// Where inside the grabbed scrollbar thumb the pointer went down, so the
    /// drag keeps that grip: centering the thumb under the finger instead would
    /// throw the view by half a thumb every time a long thumb is caught.
    float scroll_grab = 0.0F;

    bool dragging = false;
    std::size_t caret = 0;
    std::size_t anchor = 0;

    /// The source span of every visual row of the multi-line area's selection,
    /// rebuilt only when the layout it was measured on changes, so a selection
    /// that merely stays put does not rescan the run every frame.
    std::shared_ptr<const text_detail::text_layout> row_spans_layout;

    std::vector<text_detail::row_byte_span> row_spans;
};

/// The destination and the rate of one eased animation, handed to `approach`
/// as a single value so a speed can never land in a target's slot.
struct glide {
    float target = 0.0F;
    float speed = 0.0F;
};

/// Touch gestures recognized for the current frame, in dp.
struct touch_gesture {
    point pan_delta{};
    float zoom_scale = 1.0F;
    point zoom_anchor{};
    point long_press_position{};
    bool panning = false;
    bool pinching = false;
    bool long_pressed = false;
    bool suppress_click = false;
    bool tap_pending = false;

    bool finger_down = false;

    /// True on the frame a finger lifted (also after a canceled touch), so a
    /// long-press drag can end even though its synthetic click was suppressed.
    bool finger_released = false;
};

/// The per-frame drawing and input state every widget reads and writes.
struct frame_state {
    gpu::renderer *gpu = nullptr;
    draw_list *draw = nullptr;
    text_engine *text = nullptr;

    float scale = 1.0F;

    /// The extent a screen lays out in: (0, 0) is the top-left of the area the
    /// system never covers, so a page built from these numbers cannot land
    /// under a notch or a navigation bar.
    int dp_width = 0;

    int dp_height = 0;
    int pixel_width = 0;
    int pixel_height = 0;

    /// The whole window in the same coordinates, whose origin therefore lies
    /// before the layout origin: filling this rect paints every pixel, which is
    /// what uncontrolled footage and a screen's backdrop need.
    rect viewport;

    float dt = 0.0F;

    point mouse;
    bool mouse_down = false;
    bool mouse_pressed = false;
    bool mouse_released = false;
    bool right_pressed = false;
    bool middle_pressed = false;
    bool middle_down = false;
    float wheel = 0.0F;
    bool wheel_used = false;

    /// The area an open dropdown panel takes, so the wheel is left to the
    /// popup. It is written the moment the panel's rectangle is known and the
    /// popup is queued, so a region drawn later in the same frame already
    /// yields; several popups in one frame let the last write win.
    rect popup_wheel_area{};

    /// The box of the text area that holds the focus and can scroll. A region
    /// drawn after it reads the same frame's claim; a region that encloses it
    /// draws first and so reads the previous frame's claim, which is why the
    /// value is published while the area is queued as a popup and survives the
    /// frame rather than being reset before the screen runs.
    rect text_scroll_area{};

    touch_gesture touch;

    std::vector<key_event> keys;
    std::string text_input;
    std::string composition;

    /// Controls drawn while false still paint but take no pointer input.
    bool interactive = true;

    /// A screen fade or menu keeps every control from reacting.
    bool blocked = false;

    /// How many scroll regions are open this frame. `scroll_area` raises it and
    /// `scroll_area_end` only pops the clip stack while it is positive, so one
    /// region that forgot its end cannot leave every later region clipped.
    int scroll_depth = 0;

    widget_id pressed_id = 0;
    widget_id focus_id = 0;
    bool focus_clicked = false;

    /// The widget the finger is currently captured by: a scrollbar thumb, a
    /// seek bar, a dragged card. A scroll region that is not the owner refuses
    /// the touch pan for the frame, so a control that grabbed the finger never
    /// loses it to the page underneath. Widgets claim it while their drag lives
    /// and the claim only survives a frame while a finger is still down.
    widget_id touch_capture = 0;

    /// The text field that owns the platform text input this frame; zero stops
    /// text input and hides the on-screen keyboard.
    widget_id text_focus_id = 0;

    rect text_focus_box;
    float text_focus_cursor = 0.0F;

    /// Where the caret sits, so the interface lifts only as far as the
    /// on-screen keyboard needs to keep the caret visible.
    rect text_focus_caret;

    std::unordered_map<widget_id, widget_state> widgets;

    /// Popups such as dropdown panels, drawn after the screen they belong to.
    std::vector<std::function<void()>> popups;

    /// Callbacks drawn above the screen cover, so a readout such as the frame
    /// counter stays visible while a transition blackens everything else.
    std::vector<std::function<void()>> readouts;

    widget_state &state(widget_id id) { return widgets[id]; }

    /// Whether the pointer is over an interactive area. The hit is narrowed to
    /// the draw list's active clip, so a control a scroll region has already
    /// painted past cannot answer the pointer from where it is no longer shown;
    /// with no clip in effect the whole viewport is live. Scrollbar grabs and
    /// the bar's own hover bypass this and test their wide band directly, so a
    /// thumb the clip trims stays catchable.
    [[nodiscard]] bool hot(const rect &area) const {
        if (!interactive || blocked || area.empty() || !area.contains(mouse)) {
            return false;
        }

        return draw == nullptr || draw->clip().contains(mouse);
    }

    /// Advances a hover or press animation toward its target; reports whether
    /// the value still changes.
    bool approach(float &value, const glide &goal) const;

    /// Consumes the first non-repeated press of one key.
    bool consume_key(std::uint32_t keycode);
};

struct button_style {
    bool primary = false;

    /// Paints a destructive action, such as deleting or removing a voice.
    bool danger = false;

    bool disabled = false;
    int font_size = 18;
    text_align align = text_align::Center;
    float alpha = 1.0F;

    /// Scales only the background fill's opacity, leaving the stroke and label
    /// on the full `alpha`. A control over live footage can keep a see-through
    /// face without dimming its outline or text; the share is applied after the
    /// opaque state blend, so the face stays constant across rest, hover and
    /// press while those colors still interpolate between themselves.
    float face_alpha = 1.0F;
};

/// What a text field reports after it has consumed this frame's input.
struct text_input_result {
    bool changed = false;
    bool submitted = false;
    bool focused = false;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FRAME_H
