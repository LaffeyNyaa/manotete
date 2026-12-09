#pragma once

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::theme {

/** Every screen sits on a pure black backdrop. */
inline constexpr color backdrop = rgb(0x000000);

/** Inset list and edit panels. */
inline constexpr color panel = rgb(0x101015);

/** Card and control surfaces. */
inline constexpr color surface = rgb(0x121218);

inline constexpr color card_top = rgb(0x1B1B23);

/** Modal and dropdown bodies. */
inline constexpr color dialog = rgb(0x17171E);

inline constexpr color dialog_top = rgb(0x1F1F27);
inline constexpr color dialog_bottom = rgb(0x16161C);

/** Full-screen dim layer under a modal. */
inline constexpr color dim = rgb(0x000000, 0xB3);

/** Button faces; hover brightens, press darkens. */
inline constexpr color control = rgb(0x1A1A21);

inline constexpr color control_hover = rgb(0x2A2A33);
inline constexpr color control_press = rgb(0x0D0D12);
inline constexpr color control_disabled = rgb(0x1A1A21, 0xAA);

/** Text inputs. */
inline constexpr color input = rgb(0x14141A);

inline constexpr color input_focus = rgb(0x1A1A21);

/** Strokes. */
inline constexpr color border = rgb(0x2E2E38);

inline constexpr color border_hover = rgb(0xD42A3A, 0x80);
inline constexpr color border_press = rgb(0x7A1018);
inline constexpr color border_strong = rgb(0x3E3E4A);
inline constexpr color border_focus = rgb(0xD42A3A);
inline constexpr color border_disabled = rgb(0x2E2E38, 0xAA);

/** Text. */
inline constexpr color body_text = rgb(0xEDEDF2);

inline constexpr color body_text_hover = rgb(0xFFFFFF);
inline constexpr color secondary = rgb(0x9FA0AC);
inline constexpr color disabled_text = rgb(0xEDEDF2, 0x80);
inline constexpr color error = rgb(0xE8505E);

/** Accent. */
inline constexpr color accent = rgb(0xD42A3A);

inline constexpr color accent_hover = rgb(0xE8505E);
inline constexpr color accent_press = rgb(0xA61C28);
inline constexpr color accent_deep = rgb(0x7A1018);
inline constexpr color accent_soft = rgb(0xD42A3A, 0x55);
inline constexpr color accent_line = rgb(0xD42A3A, 0x66);
inline constexpr color accent_gradient_top = rgb(0xE8505E);
inline constexpr color accent_gradient_bottom = rgb(0xA61C28);

/** Secondary text on accent fills. */
inline constexpr color on_accent = rgb(0xFFFFFF);

/** Scroll bars. */
inline constexpr color scroll_track = rgb(0x2E2E38, 0x66);

inline constexpr color scroll_bar = rgb(0x3E3E48);

/** Selected tab face. */
inline constexpr color tab_selected = rgb(0x1E1418);

/** Card name bar drawn over the image. */
inline constexpr color card_bar = rgb(0x050507, 0xA6);

inline constexpr color card_bar_line = rgb(0xFFFFFF, 0x14);

inline constexpr float control_radius = 6.0f;
inline constexpr float input_radius = 8.0f;
inline constexpr float card_radius = 10.0f;
inline constexpr float panel_radius = 12.0f;
inline constexpr float stroke = 1.0f;

/** Height of the Confirm/Cancel row every modal shares. */
inline constexpr float modal_footer_height = 40.0f;

inline constexpr int body_size = 18;
inline constexpr int small_size = 16;
inline constexpr int section_size = 22;
inline constexpr int title_size = 26;
inline constexpr int card_name_size = 18;

} // namespace manotete::engine::ui::theme
