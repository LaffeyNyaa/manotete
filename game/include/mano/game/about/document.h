#pragma once

#include <string>
#include <string_view>

namespace mano::game::about {

/** Renders an embedded license text for the About pane: hard wraps the
    upstream published inside one paragraph are rejoined, a blank line starts a
    new paragraph, and a symbol the interface font cannot draw is folded to
    ASCII while drawing, so the stored file is never changed. */
std::string format_license(std::string_view text);

/** Renders this project's Markdown documents for the About pane: heading,
    quote, emphasis, code-span and link markers are folded away and bullets
    keep one line each, so the written offer reads as prose beside the license
    pages; the same folding and reflow as a license text applies on top. */
std::string format_markdown(std::string_view text);

} // namespace mano::game::about
