#ifndef MANOTETE_GAME_NET_SCRIPT_FILE_COLLECTOR_H
#define MANOTETE_GAME_NET_SCRIPT_FILE_COLLECTOR_H

#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "manotete/game/data/script.h"
#include "manotete/game/net/script_host.h"

namespace manotete::game::data {
class store;
} // namespace manotete::game::data

namespace manotete::game::net::detail {
/// The catalogued files one script document needs from the store it was read
/// from, collected once so a script's publish and its snapshot agree on what
/// the room must offer.
class script_file_collector {
  public:
    /// Every catalogued file one script document needs from the store it was
    /// read from: its document, the bound map's scene images and music, the
    /// sprites its actors stand in and the recorded voices its lines carry,
    /// with absolute paths in that store.
    /// @param store Read-only data::store borrowed for the call.
    /// @param script Script document being edited or exported.
    /// @return The collected files, empty when the document names none.
    /// @throws std::bad_alloc when allocating paths or the file list.
    [[nodiscard]] static std::vector<script_publish_file>
    collect(const data::store &store, const data::script_document &script);

  private:
    static void append_file(std::vector<script_publish_file> &files,
                            std::unordered_set<std::string> &seen,
                            resource_kind kind, std::string_view rel);

    static void append_actor_sprite(const data::store &store,
                                    std::vector<script_publish_file> &files,
                                    std::unordered_set<std::string> &seen,
                                    const data::script_actor &actor);

    static void append_script_line_files(
        const data::store &store, std::vector<script_publish_file> &files,
        std::unordered_set<std::string> &seen, const data::script_line &line);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_SCRIPT_FILE_COLLECTOR_H
