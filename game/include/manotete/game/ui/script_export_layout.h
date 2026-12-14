#ifndef MANOTETE_GAME_UI_SCRIPT_EXPORT_LAYOUT_H
#define MANOTETE_GAME_UI_SCRIPT_EXPORT_LAYOUT_H

namespace manotete::game::ui::script_export {
/** Gap both export dialogs keep between their last content row and the footer.
 */
inline constexpr float footer_gap = 16.0f;

/** Width of the progress dialog; the settings dialog is measured separately
    because it has to fit three labelled dropdown rows. */
inline constexpr float progress_width = 520.0f;

/** The job caps its own progress just below one while the encoder still drains
    frames, so the shares below split the bar without ever moving it backwards.
 */
inline constexpr float rendering_complete = 0.99f;

inline constexpr float preparing_share = 0.08f;
inline constexpr float rendering_share = 0.86f;
inline constexpr float finishing_share = 0.06f;
} // namespace manotete::game::ui::script_export

#endif // MANOTETE_GAME_UI_SCRIPT_EXPORT_LAYOUT_H
