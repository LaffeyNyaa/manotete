#ifndef MANOTETE_GAME_NET_SESSION_SCRIPTS_H
#define MANOTETE_GAME_NET_SESSION_SCRIPTS_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/net/character_json.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
class session;

/// Internal component of a live session, implemented in one translation unit.
class session_scripts {
  public:
    explicit session_scripts(session &owner);
    ~session_scripts();
    session_scripts(const session_scripts &) = delete;
    session_scripts &operator=(const session_scripts &) = delete;
    session_scripts(session_scripts &&) = delete;
    session_scripts &operator=(session_scripts &&) = delete;

    [[nodiscard]] bool pending_upload(std::string_view name) const;
    [[nodiscard]] bool listed_room_script(std::string_view name) const;
    [[nodiscard]] std::size_t occupied_script_slots() const;

    void handle_build_failure(std::string_view rel,
                              script::room_snapshot_status status);

    void set_script_feedback(std::string_view key);
    void submit_room_script_add(std::string_view name);
    void pump_script_uploads();
    void apply_room_script_list(const message_script_list &list);
    void apply_room_script_result(const message_script_result &result);
    void clear_script_uploads();

    [[nodiscard]] bool script_available() const;
    [[nodiscard]] std::vector<std::string> script_library() const;
    [[nodiscard]] std::vector<play::script_entry> script_added() const;
    [[nodiscard]] std::vector<std::string> script_teleport_scenes() const;
    [[nodiscard]] bool script_playing() const;
    [[nodiscard]] std::string script_playing_name() const;
    void submit_script_add(std::string_view name);
    void submit_script_remove(std::string_view name);

    void submit_script_play(std::string_view name,
                            std::optional<int> teleport_scene);

    void submit_script_stop();
    [[nodiscard]] std::uint64_t script_feedback_generation() const;
    [[nodiscard]] std::string script_feedback_text() const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_SCRIPTS_H
