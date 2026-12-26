#ifndef MANOTETE_GAME_UI_SERVER_ROWS_H
#define MANOTETE_GAME_UI_SERVER_ROWS_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/net/lobby.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/lobby_list_internal_types.h"

namespace manotete::game::core {
class game;
struct lobby_server;
} // namespace manotete::game::core

namespace manotete::game::ui::detail {
/// The list rows carry the same few texts every frame, so the formatting runs
/// only when the probe, the stored entry or the language moved, and the sort
/// order is re-asked only when a probe that could change it did.
class server_rows {
  public:
    static server_rows &instance();

    /// The name a row shows, falling back to the default name for its index.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param index Zero-based index into the surrounding list.
    /// @param status Probe answer the row displays.
    /// @return The label formatted for the row.
    /// @throws std::bad_alloc when the label is formatted.
    static std::string entry_label(const core::game &game, std::size_t index,
                                   const net::server_probe_status &status);

    /// The four texts of one row, refreshed only when its inputs moved.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param index Zero-based index into the surrounding list.
    /// @param entry Stored server the row shows.
    /// @return Borrowed labels describing the row.
    /// @throws std::bad_alloc when a cached text is reformatted.
    server_row_labels labels(core::game &game, std::size_t index,
                             const core::lobby_server &entry);

    /// The order only follows reach and latency, so a name-only probe answer
    /// rewrites no text row and triggers no resort.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return The resulting collection, empty when there is nothing to report.
    /// @throws std::bad_alloc when allocating state or buffers.
    const std::vector<std::size_t> &order(core::game &game);

    /// Reach of the last cached probe; `labels` refreshes it for the row.
    /// @param index Zero-based index into the surrounding list.
    /// @return True when the operation succeeded; false on refusal or failure.
    [[nodiscard]] bool incompatible(std::size_t index) const;

  private:
    struct row {
        net::server_probe_status probe;

        /// The last probe the sort order saw. It stays apart from `probe`:
        /// storing the fresh status here would also mark the labels as
        /// current and leave a row showing an old count or the pending
        /// placeholder after the probe answers.
        net::server_reach ordered_reach = net::server_reach::Unknown;

        std::uint32_t ordered_latency_ms = 0;
        std::string entry_name;
        std::string entry_address;
        std::string language;
        std::string name;
        std::string players;
        std::string latency;
    };

    /// The browser answers with a reference; the by-value net wrapper would
    /// copy the probe's name on every visible row of every frame.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param address Borrowed UTF-8 text; must outlive the call.
    static const net::server_probe_status &probe(const core::game &game,
                                                 std::string_view address);

    row &slot_for(core::game &game, std::size_t index,
                  const core::lobby_server &entry);

    std::vector<row> rows;
    std::vector<std::size_t> sort_order;
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SERVER_ROWS_H
