#ifndef MANOTETE_GAME_NET_SERVER_BROWSER_H
#define MANOTETE_GAME_NET_SERVER_BROWSER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/core/settings.h"

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::net {
/// No more servers than this may be saved; the settings file and the join list
/// share the bound so a hand-edited file cannot grow it without limit.
inline constexpr std::size_t max_saved_servers = core::lobby_server_limit;

enum class server_edit : std::uint8_t { Ok = 0, Invalid, Duplicate, Full };

enum class server_reach : std::uint8_t {
    Unknown = 0,
    Online,
    Offline,
    Incompatible,
};

/// What the join list knows about one saved server. The name is kept across a
/// failed probe, so an unreachable row still shows the room it last reported.
struct server_probe_status {
    server_reach reach = server_reach::Unknown;
    std::string name;
    std::uint32_t players = 0;
    std::uint32_t capacity = 0;
    std::uint32_t latency_ms = 0;
    bool protocol_mismatch = false;
};

/// One saved server before ordering: the settings index its row draws and what
/// its latest probe reported.
struct server_rank {
    std::size_t index = 0;
    server_reach reach = server_reach::Unknown;
    std::uint32_t latency_ms = 0;
};

/// Probes the saved join servers with the lightweight query message, a few at a
/// time, and keeps each server's last answer for the join list to draw. It owns
/// its own network hosts, so probing never touches the room session.
class server_browser {
  public:
    server_browser();
    ~server_browser();
    server_browser(const server_browser &) = delete;
    server_browser &operator=(const server_browser &) = delete;
    server_browser(server_browser &&) = delete;
    server_browser &operator=(server_browser &&) = delete;

    /// Replaces the probed set with `addresses`: addresses that stay keep their
    /// last answer, so a refresh does not blank or reorder the list before the
    /// new answers arrive.
    void refresh(const std::vector<std::string> &addresses);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update();

    /// Stops every outstanding probe, keeping the answers already learned.
    void cancel();

    /// Whether a probe is running or still queued.
    [[nodiscard]] bool active() const;

    /// The last answer for one saved address, or a default status when the
    /// address was not probed in the current set.
    [[nodiscard]] const server_probe_status &
    status(std::string_view address) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/// Orders the saved-server rows by latency ascending while online, then the
/// incompatible rows, then the unreachable and pending rows, each group keeping
/// the order the servers were added.
/// @param rows Saved-server rows with their latest probe outcome.
/// @return Indices into `rows` in display order.
/// @throws std::bad_alloc when building the order allocates.
std::vector<std::size_t> rank_server_rows(const std::vector<server_rank> &rows);

/// The last probe answer for one saved address, or a default status when that
/// address is not probed in the current set.
/// @param game Game instance holding the browser.
/// @param address Saved server address to look up.
/// @return The latest probe status for `address`.
server_probe_status probe_status(const core::game &game,
                                 std::string_view address);

/// The display indices of the saved servers in join-list order.
/// @param game Game instance holding the saved server list and browser.
/// @return Indices into the saved server list in display order.
/// @throws std::bad_alloc when building the order allocates.
std::vector<std::size_t> server_display_order(const core::game &game);

/// The label a row falls back on when its probe has no live name: the last name
/// the server reported, or its canonical address when none was ever learned.
/// @param game Game instance holding the saved server list.
/// @param index Index into the saved server list.
/// @return The fallback label, empty when `index` is out of range.
/// @throws std::bad_alloc when canonicalizing the address allocates.
std::string server_default_name(const core::game &game, std::size_t index);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_BROWSER_H
