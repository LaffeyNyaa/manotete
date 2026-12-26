#ifndef MANOTETE_GAME_UI_BOTS_STATS_CAPTION_H
#define MANOTETE_GAME_UI_BOTS_STATS_CAPTION_H

#include <cstdint>
#include <memory>
#include <string>

namespace manotete::game::ui::detail {
/// The footer repeats one composed line every frame while the panel stays
/// open, so the string waits behind the two counters and the language: one
/// caption serves every open panel, and it is rebuilt only when the key it
/// folds changed.
class bots_stats_caption {
  public:
    bots_stats_caption();
    ~bots_stats_caption();

    bots_stats_caption(const bots_stats_caption &) = delete;
    bots_stats_caption &operator=(const bots_stats_caption &) = delete;
    bots_stats_caption(bots_stats_caption &&) = delete;
    bots_stats_caption &operator=(bots_stats_caption &&) = delete;

    /// The one caption the footer draws from, held for the life of the game so
    /// reopening the window reuses the line it composed.
    static bots_stats_caption &instance();

    /// The footer line for these counters: the context token count and the
    /// cache share, composed in the current language and kept until either
    /// counter or the language changes.
    /// @param context_tokens The bot's context size the footer reports.
    /// @param cache_permille The cached share of that context, in permille.
    /// @return Borrowed composed line, valid until the next call changes it.
    /// @throws std::bad_alloc when formatting the line allocates.
    const std::string &text(std::uint32_t context_tokens,
                            std::uint32_t cache_permille);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_BOTS_STATS_CAPTION_H
