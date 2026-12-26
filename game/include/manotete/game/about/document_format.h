#ifndef MANOTETE_GAME_ABOUT_DOCUMENT_FORMAT_H
#define MANOTETE_GAME_ABOUT_DOCUMENT_FORMAT_H

#include <string>
#include <string_view>

namespace manotete::game::about::detail {
/// Folds an embedded document to the prose the About pane shows, so the stored
/// file is never rewritten: a symbol the interface font cannot draw becomes
/// ASCII, the upstream's hard wraps are rejoined inside each paragraph, and a
/// Markdown document keeps its headings, bullets and quotes as separate blocks.
class document_format {
  public:
    /// Renders an embedded license text: the upstream's hard wraps are rejoined
    /// inside each paragraph and a blank line starts a new one.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::string format_license(std::string_view text);

    /// Renders this project's Markdown documents: heading, quote, emphasis,
    /// code-span and link markers are folded away and bullets keep one line
    /// each.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::string format_markdown(std::string_view text);

  private:
    struct impl;
};
} // namespace manotete::game::about::detail

#endif // MANOTETE_GAME_ABOUT_DOCUMENT_FORMAT_H
