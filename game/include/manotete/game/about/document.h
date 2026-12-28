#ifndef MANOTETE_GAME_ABOUT_DOCUMENT_H
#define MANOTETE_GAME_ABOUT_DOCUMENT_H

#include <string>
#include <string_view>

namespace manotete::game::about {
/// Renders an embedded license text for the About pane: the upstream's hard
/// wraps are rejoined inside each paragraph, a blank line starts a new one, and
/// symbols the interface font cannot draw are folded to ASCII while drawing, so
/// the stored file is never changed.
/// @throws std::bad_alloc when building the formatted text allocates.
std::string format_license(std::string_view text);

/// Renders this project's Markdown documents for the About pane: heading,
/// quote, emphasis, code-span and link markers are folded away and bullets keep
/// one line each, so the written offer reads as prose beside the license pages.
std::string format_markdown(std::string_view text);

/// Whether the build embedded `file`, without forcing the inflate, so the row
/// list can be filtered every frame cheaply.
bool embedded_license_present(std::string_view file);
} // namespace manotete::game::about

#endif // MANOTETE_GAME_ABOUT_DOCUMENT_H
