#ifndef MANO_ENGINE_UI_THEME_H
#define MANO_ENGINE_UI_THEME_H

#include "manotete/engine/ui/color.h"

// Every colour is a plain constant: C cannot initialise one with a function
// call, so the values are built once in the translation unit owning the theme.

/// Page background every screen paints on.
extern const mano_color_t mano_theme_backdrop;

/// Inset list and edit panels.
extern const mano_color_t mano_theme_panel;

/// Card and control surface, painted flat.
extern const mano_color_t mano_theme_surface;

/// Modal and dropdown bodies, painted flat as a single tone.
extern const mano_color_t mano_theme_dialog;

/// Full-screen dim layer under a modal.
extern const mano_color_t mano_theme_dim;

/// Button faces; hover brightens, press darkens.
extern const mano_color_t mano_theme_control;

extern const mano_color_t mano_theme_control_hover;

extern const mano_color_t mano_theme_control_press;

extern const mano_color_t mano_theme_control_disabled;

/// Text inputs.
extern const mano_color_t mano_theme_input;

/// Input face while the field holds focus.
extern const mano_color_t mano_theme_input_focus;

/// Rest stroke of every widget.
extern const mano_color_t mano_theme_border;

/// Neutral stroke a clickable control lifts to on hover and press.
extern const mano_color_t mano_theme_border_hover;

extern const mano_color_t mano_theme_border_press;

/// Stroke for a control that must read as raised above the rest: an open
/// dropdown, a selected row.
extern const mano_color_t mano_theme_border_strong;

/// The one step `border_strong` lifts to while a primary control is hovered.
extern const mano_color_t mano_theme_border_primary_hover;

/// Stroke a focused text input or text area eases to; a neutral bright step
/// above `border_strong` so the active field reads apart from idle ones.
extern const mano_color_t mano_theme_border_focus;

extern const mano_color_t mano_theme_border_disabled;

extern const mano_color_t mano_theme_body_text;

extern const mano_color_t mano_theme_body_text_hover;

/// Hints, captions and other de-emphasised text.
extern const mano_color_t mano_theme_secondary;

extern const mano_color_t mano_theme_disabled_text;

/// Emphasis fill: a lifted dark face that separates a primary button or
/// checked box from ordinary controls without a bright slab.
extern const mano_color_t mano_theme_primary;

extern const mano_color_t mano_theme_primary_hover;

extern const mano_color_t mano_theme_primary_press;

/// Text and marks drawn on primary fills.
extern const mano_color_t mano_theme_on_primary;

/// The accent family: meter fills only (slider, progress bar, replay timeline
/// fill and cursor). Never a button, checkbox, focus stroke or selection tint.
extern const mano_color_t mano_theme_blue;

extern const mano_color_t mano_theme_blue_hover;

extern const mano_color_t mano_theme_blue_press;

/// Background tint of a selected row or panel, and the resting track a progress
/// bar fills.
extern const mano_color_t mano_theme_selected;

/// Highlight behind selected text inside editors; not a control tint.
extern const mano_color_t mano_theme_selection;

/// Scrollbar channel behind the thumb.
extern const mano_color_t mano_theme_scroll_track;

/// Scrollbar thumb at rest; it brightens on hover and drag.
extern const mano_color_t mano_theme_scroll_bar;

/// Card name bar drawn over the image.
extern const mano_color_t mano_theme_card_bar;

extern const mano_color_t mano_theme_card_bar_line;

/// Invalid input and failure messages, never decoration.
extern const mano_color_t mano_theme_error;

/// Fill of a destructive control: the delete cross and its confirmation.
extern const mano_color_t mano_theme_danger;

extern const mano_color_t mano_theme_danger_hover;

extern const mano_color_t mano_theme_danger_press;

/// Dark stroke framing a danger fill.
extern const mano_color_t mano_theme_danger_deep;

/// Faint danger wash over a row, when a row only hints at destruction.
extern const mano_color_t mano_theme_danger_soft;

/// Text and marks on a danger fill.
extern const mano_color_t mano_theme_on_danger;

/// Corner radius of an ordinary control.
#define MANO_THEME_CONTROL_RADIUS 8.0F

/// Corner radius of a text input.
#define MANO_THEME_INPUT_RADIUS 8.0F

/// Corner radius of a card.
#define MANO_THEME_CARD_RADIUS 12.0F

/// Corner radius of a panel, dialog or dropdown body.
#define MANO_THEME_PANEL_RADIUS 14.0F

/// The one stroke width every framed surface uses.
#define MANO_THEME_STROKE 1.0F

/// Height of the Confirm/Cancel row every modal shares.
#define MANO_THEME_MODAL_FOOTER_HEIGHT 40.0F

/// Body text size in dp.
#define MANO_THEME_BODY_SIZE 18

/// Caption and hint text size in dp.
#define MANO_THEME_SMALL_SIZE 16

/// Section heading size in dp.
#define MANO_THEME_SECTION_SIZE 22

/// Page and dialog title size in dp.
#define MANO_THEME_TITLE_SIZE 26

/// Card name size in dp.
#define MANO_THEME_CARD_NAME_SIZE 18

#endif // MANO_ENGINE_UI_THEME_H
