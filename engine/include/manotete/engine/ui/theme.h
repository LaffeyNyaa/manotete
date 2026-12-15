#ifndef MANOTETE_ENGINE_UI_THEME_H
#define MANOTETE_ENGINE_UI_THEME_H

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::theme {
/** Page background every screen paints on. */
const color backdrop = rgb(0x000000);

/** Inset list and edit panels. */
const color panel = rgb(0x0D0E12);

/** Card and control surface, painted flat. */
const color surface = rgb(0x14161B);

/** Modal and dropdown bodies, painted flat as a single tone. */
const color dialog = rgb(0x17191F);

/** Full-screen dim layer under a modal. */
const color dim = rgb(0x000000, 0xB3);

/** Button faces; hover brightens, press darkens. */
const color control = rgb(0x1C1F26);

const color control_hover = rgb(0x272B35);
const color control_press = rgb(0x14161B);
const color control_disabled = rgb(0x1C1F26, 0xAA);

/** Text inputs. */
const color input = rgb(0x16181E);

/** Input face while the field holds focus. */
const color input_focus = rgb(0x1C1F26);

/** Rest stroke of every widget. */
const color border = rgb(0x2A2E38);

/** Neutral stroke a clickable control lifts to on hover and press. */
const color border_hover = rgb(0x4A5060);

const color border_press = rgb(0x3A3F4C);

/** Stroke for a control that must read as raised above the rest: an open
    dropdown, a selected tab. */
const color border_strong = rgb(0x565D6E);

/** The one step border_strong lifts to while a primary control is hovered. */
const color border_primary_hover = rgb(0x6B7385);

/** Stroke a focused text input or text area eases to; a neutral bright step
    above border_strong so the active field reads apart from idle ones. */
const color border_focus = rgb(0x7A8296);

const color border_disabled = rgb(0x2A2E38, 0xAA);

const color body_text = rgb(0xE8EAF0);
const color body_text_hover = rgb(0xFFFFFF);

/** Hints, captions and other de-emphasised text. */
const color secondary = rgb(0x9298A8);

const color disabled_text = rgb(0xE8EAF0, 0x80);

/** Emphasis fill: a lifted dark face that separates a primary button or
    checked box from ordinary controls without a bright slab. */
const color primary = rgb(0x2B303C);

const color primary_hover = rgb(0x353B4A);
const color primary_press = rgb(0x1E222B);

/** Text and marks drawn on primary fills. */
const color on_primary = rgb(0xFFFFFF);

/** The accent family: meter fills only (slider, progress bar, replay timeline
    fill and cursor). Never a button, checkbox, focus stroke or selection tint —
    those stay neutral; blue appears nowhere outside these fills. */
const color blue = rgb(0x3D7BF7);

const color blue_hover = rgb(0x5C90FF);
const color blue_press = rgb(0x2E62D6);

/** Background tint of a selected row, tab or panel, and the resting track a
    progress bar fills. */
const color selected = rgb(0x22252E);

/** Highlight behind selected text inside editors; not a control tint. */
const color selection = rgb(0x3D4454);

/** Scrollbar channel behind the thumb. */
const color scroll_track = rgb(0x2A2E38, 0x66);

/** Scrollbar thumb at rest; it brightens on hover and drag. */
const color scroll_bar = rgb(0x3F4450);

/** Card name bar drawn over the image. */
const color card_bar = rgb(0x08090C, 0xA6);

const color card_bar_line = rgb(0xFFFFFF, 0x14);

/** Invalid input and failure messages, never decoration. */
const color error = rgb(0xE5484D);

/** Fill of a destructive control: the delete cross and its confirmation. */
const color danger = rgb(0xE5484D);

const color danger_hover = rgb(0xF0606A);
const color danger_press = rgb(0xC43A40);

/** Dark stroke framing a danger fill. */
const color danger_deep = rgb(0x8A2126);

/** Faint danger wash over a row, when a row only hints at destruction. */
const color danger_soft = rgb(0xE5484D, 0x33);

/** Text and marks on a danger fill. */
const color on_danger = rgb(0xFFFFFF);

inline constexpr float control_radius = 8.0F;
inline constexpr float input_radius = 8.0F;
inline constexpr float card_radius = 12.0F;
inline constexpr float panel_radius = 14.0F;
inline constexpr float stroke = 1.0F;

/** Height of the Confirm/Cancel row every modal shares. */
inline constexpr float modal_footer_height = 40.0F;

inline constexpr int body_size = 18;
inline constexpr int small_size = 16;
inline constexpr int section_size = 22;
inline constexpr int title_size = 26;
inline constexpr int card_name_size = 18;
} // namespace manotete::engine::ui::theme

#endif // MANOTETE_ENGINE_UI_THEME_H
