#ifndef MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_H
#define MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_H
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
class play_script_panel {
  public:
    /// The gaps and the status size the window's two panes share, so the list
    /// and the details keep one spacing instead of drifting apart.
    static constexpr float script_pane_gap = 16.0F;

    static constexpr float script_row_gap = 4.0F;

    static constexpr int script_status_size = 14;

    /// The status one script row shows: whether every player already holds it.
    /// @param entry Single element of the caller's collection, read only.
    /// @param playing True while playback or a recording is active.
    /// @return Borrowed UTF-8 text valid while the underlying state lives.
    static std::string_view script_status(const play::script_entry &entry,
                                          std::string_view playing);

    play_script_panel();
    ~play_script_panel();
    play_script_panel(const play_script_panel &) = delete;
    play_script_panel &operator=(const play_script_panel &) = delete;
    play_script_panel(play_script_panel &&) = delete;
    play_script_panel &operator=(play_script_panel &&) = delete;

    void refresh_script_entries(const play::room_driver &driver);
    void refresh_teleport_options(play::room_driver &driver);
    void refresh_library_options(play::room_driver &driver);

    std::shared_ptr<const std::vector<std::string>> &script_library_options();

    [[nodiscard]] const std::shared_ptr<const std::vector<std::string>> &
    script_library_options() const;

    std::shared_ptr<const std::vector<std::string>> &script_teleport_options();

    [[nodiscard]] const std::shared_ptr<const std::vector<std::string>> &
    script_teleport_options() const;

    std::vector<play::script_entry> &script_entries();
    [[nodiscard]] const std::vector<play::script_entry> &script_entries() const;
    std::string &script_selected();
    [[nodiscard]] const std::string &script_selected() const;
    std::string &script_add_choice();
    [[nodiscard]] const std::string &script_add_choice() const;
    std::string &script_playing_name();
    [[nodiscard]] const std::string &script_playing_name() const;
    std::string &script_counts();
    [[nodiscard]] const std::string &script_counts() const;
    std::string &script_feedback();
    [[nodiscard]] const std::string &script_feedback() const;
    std::uint64_t &script_feedback_seen();
    [[nodiscard]] const std::uint64_t &script_feedback_seen() const;
    std::string &voice_status_text();
    [[nodiscard]] const std::string &voice_status_text() const;
    std::string &voice_status_next();
    [[nodiscard]] const std::string &voice_status_next() const;
    std::optional<int> &script_teleport();
    [[nodiscard]] const std::optional<int> &script_teleport() const;
    std::uint32_t &script_counts_scenes();
    [[nodiscard]] const std::uint32_t &script_counts_scenes() const;
    std::uint32_t &script_counts_lines();
    [[nodiscard]] const std::uint32_t &script_counts_lines() const;
    float &script_refresh_delay();
    [[nodiscard]] const float &script_refresh_delay() const;
    fade &script();
    [[nodiscard]] const fade &script() const;
    fade &script_add();
    [[nodiscard]] const fade &script_add() const;
    fade &script_delete();
    [[nodiscard]] const fade &script_delete() const;
    fade &voice_status();
    [[nodiscard]] const fade &voice_status() const;
    bool &script_open();
    [[nodiscard]] const bool &script_open() const;
    bool &script_add_open();
    [[nodiscard]] const bool &script_add_open() const;
    bool &script_delete_open();
    [[nodiscard]] const bool &script_delete_open() const;
    bool &script_dropdown_open();
    [[nodiscard]] const bool &script_dropdown_open() const;
    bool &script_teleport_dropdown_open();
    [[nodiscard]] const bool &script_teleport_dropdown_open() const;
    bool &script_entries_valid();
    [[nodiscard]] const bool &script_entries_valid() const;
    bool &script_teleport_built();
    [[nodiscard]] const bool &script_teleport_built() const;
    bool &script_stage_live();
    [[nodiscard]] const bool &script_stage_live() const;
    bool &script_was_active();
    [[nodiscard]] const bool &script_was_active() const;
    bool &voice_status_swapping();
    [[nodiscard]] const bool &voice_status_swapping() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_H
