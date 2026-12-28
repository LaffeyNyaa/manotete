#ifndef MANOTETE_GAME_ABOUT_EMBEDDED_DOCUMENTS_H
#define MANOTETE_GAME_ABOUT_EMBEDDED_DOCUMENTS_H

#include <memory>
#include <string_view>

namespace manotete::game::about {
/// The About documents arrive as one raw DEFLATE arena so the binary carries
/// their compressed bytes; the arena inflates on the first text request, which
/// is exactly when the pane first builds a document, and then lives for the
/// process because the pane may re-show any row at any time.
class embedded_documents {
  public:
    embedded_documents();
    ~embedded_documents();

    embedded_documents(const embedded_documents &) = delete;
    embedded_documents &operator=(const embedded_documents &) = delete;
    embedded_documents(embedded_documents &&) = delete;
    embedded_documents &operator=(embedded_documents &&) = delete;

    /// Whether the build embedded `file`, without forcing the inflate, so the
    /// row list can be filtered every frame cheaply.
    /// @param file Borrowed document name; caller keeps ownership.
    /// @throws std::bad_alloc when the search table is materialized.
    [[nodiscard]] static bool contains(std::string_view file);

    /// The embedded About text of `file`, the one document the build carried
    /// under that name; the compressed arena inflates on the first call, so
    /// only opening the About pane pays for it. Empty when this build ships no
    /// such document, which is also how a platform-filtered row reports its
    /// absence.
    /// @param file Borrowed document name; caller keeps ownership.
    /// @throws std::bad_alloc when the arena inflates for the first time.
    [[nodiscard]] static std::string_view license_text(std::string_view file);

    /// The one arena every About row reads from.
    /// @throws std::bad_alloc when the arena is first created.
    static embedded_documents &instance();

    /// The embedded About text of `file`, the one document the build carried
    /// under that name. Empty when this build ships no such document, which is
    /// also how a platform-filtered row reports its absence.
    /// @param file Borrowed document name; caller keeps ownership.
    /// @throws std::bad_alloc when the arena inflates for the first time.
    [[nodiscard]] std::string_view text(std::string_view file);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::about

#endif // MANOTETE_GAME_ABOUT_EMBEDDED_DOCUMENTS_H
