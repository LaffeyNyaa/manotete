#ifndef MANOTETE_GAME_UI_ABOUT_H
#define MANOTETE_GAME_UI_ABOUT_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "manotete/game/ui/state.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
/// Tracks whether the license pane is fading to or from the painted document,
/// so the text is swapped only while the pane is invisible.
enum class about_document_phase : std::uint8_t { None, Out, In };

/// The pane dissolves with the recording manager's details-pane cadence.
inline constexpr float about_document_fade_in_seconds = 0.25F;

inline constexpr float about_document_fade_out_seconds = 0.3F;

/// The About page keeps its selection, painted document and both scroll offsets
/// between frames; it owns no resources.
struct about_state {
    std::size_t selected = 0;

    /// The document on screen; it lags the selection until the outgoing
    /// document has faded out.
    std::size_t document = 0;

    about_document_phase document_phase = about_document_phase::None;

    fade document_fade{
        .current = 1.0F,
        .target = 1.0F,
        .speed = 1.0F / about_document_fade_in_seconds,
    };

    /// The text of `document`, reflowed and folded for the pane.
    std::string document_text;

    bool document_ready = false;

    /// Measured height of `document_text` and the width it was measured at, so
    /// no frame re-lays out a whole license for its scroll extent; the width is
    /// zeroed whenever the text is rebuilt.
    float document_text_height = 0.0F;

    float document_text_width = 0.0F;

    float list_scroll = 0.0F;
    float text_scroll = 0.0F;
};

/// Draws the embedded license list on the left and the selected component's
/// license on the right, both scrolling on their own.
void draw_about(core::state &game);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ABOUT_H
