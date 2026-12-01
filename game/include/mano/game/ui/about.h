#pragma once

#include <string>

#include "mano/game/ui/state.h"

namespace mano::game::core {
struct state;
}

namespace mano::game::ui {

/** Tracks whether the license pane is fading to or from the painted document,
    so the document is only swapped while the pane is invisible and no text
    changes while it is on screen. */
enum class about_document_phase { None, Out, In };

/** The pane dissolves with the same cadence as the recording manager's details
    pane, so picking a row feels the same wherever the game shows a document
    beside a list. */
inline constexpr float about_document_fade_in_seconds = 0.25f;

inline constexpr float about_document_fade_out_seconds = 0.3f;

/** The About page keeps its selection, the painted document and both scroll
    offsets between frames; it owns no resources, so the whole view lives beside
    the screen it belongs to instead of behind a per-visit allocation. */
struct about_state {
    /** The highlighted row, which moves as soon as the player picks one. */
    int selected = 0;

    /** The document on screen; it lags the selection until the outgoing
        document has faded out. */
    int document = 0;

    about_document_phase document_phase = about_document_phase::None;
    fade document_fade{1.0f, 1.0f, 1.0f / about_document_fade_in_seconds};

    /** The text of `document`, reflowed and folded for the pane; it is rebuilt
        only when the document changes, so no frame re-parses a license. */
    std::string document_text;

    bool document_ready = false;
    float list_scroll = 0.0f;
    float text_scroll = 0.0f;
};

/** Draws the About page: the embedded license list on the left and the
    selected component's license on the right, both scrolling on their own. */
void draw_about(core::state &game);

} // namespace mano::game::ui
