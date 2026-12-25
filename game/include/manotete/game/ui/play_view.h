#ifndef MANOTETE_GAME_UI_PLAY_VIEW_H
#define MANOTETE_GAME_UI_PLAY_VIEW_H
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/play_items_admin.h"
#include "manotete/game/ui/play_items_backpack.h"
#include "manotete/game/ui/play_layout.h"
#include "manotete/game/ui/play_view_types.h"

namespace manotete::game::core {
class game;
}

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::net {
struct bot_info;
class session;
} // namespace manotete::game::net

namespace manotete::game::play {
struct history_line;
struct player;
struct room;
struct script_line;
} // namespace manotete::game::play

namespace manotete::game::ui {
using engine::ui::frame;

class play_stage;
class play_bots_view;
class play_history_view;
class play_notices_view;
class play_script_panel;
class play_menus;
class play_view;

using panel_body = void (play_view::*)(core::game &, frame &, float);

/// Which play panels and menus are open, and the view data they need.
class play_view {
  public:
    play_view();
    ~play_view();
    play_view(const play_view &) = delete;
    play_view &operator=(const play_view &) = delete;
    play_view(play_view &&) = delete;
    play_view &operator=(play_view &&) = delete;

    void draw(core::game &game);

    /// Draws the black cover shown while a replay package is loading.
    /// @param frame Current UI frame whose surface draws the label.
    static void draw_play_loading(frame &frame);

    /// Drops the return-to-menu confirmation without waiting for its fade.
    /// @param game Game services supplying state, settings and engine handles.
    static void close_return_menu_confirmation(core::game &game);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update(float dt);

    bool on_action(core::game &game);
    void refresh_notices(core::game &game);
    void close_menus();
    bool close_layers();

    play_stage &stage();
    [[nodiscard]] const play_stage &stage() const;
    play_bots_view &bots_view();
    [[nodiscard]] const play_bots_view &bots_view() const;
    play_history_view &history_view();
    [[nodiscard]] const play_history_view &history_view() const;
    play_notices_view &notices_view();
    [[nodiscard]] const play_notices_view &notices_view() const;
    play_script_panel &script_panel();
    [[nodiscard]] const play_script_panel &script_panel() const;
    play_menus &menu_view();
    [[nodiscard]] const play_menus &menu_view() const;

    items_admin_state &items_admin();
    [[nodiscard]] const items_admin_state &items_admin() const;

    chat_row_measure measure_chat_row(core::game &game, frame &frame,
                                      const chat_row_controls &controls);

    float draw_script_details_lines(frame &frame,
                                    const play::script_entry *selected,
                                    std::string_view playing,
                                    const rect &details,
                                    const details_lines &lines);

    std::string_view script_counts(const play::script_entry &entry);
    std::string_view self_expression_label(core::game &game);
    std::string_view self_tone_label();
    std::string_view send_label(core::game &game);
    void activate_option(core::game &game, const menu_option_row &row);

    void advance_dialog_type(frame &frame, const play::room &room,
                             engine::ui::widget_id scroll_id);

    void capture_rows(core::game &game, frame &frame, menu_option_kind kind);

    void capture_stage(const play::room &room, float opacity);

    void draw_add_footer(frame &frame, const rect &footer, float opacity,
                         bool ready);

    void draw_admin(core::game &game, frame &frame, float opacity);

    void draw_admin_entries(frame &frame, const play::room &room,
                            play::room_driver *driver, const rect &body,
                            const admin_column_metrics &metrics);

    void draw_admin_layer(core::game &game, frame &frame,
                          const panel_flags &flags);

    void draw_background(core::game &game, frame &frame, const play::room &room,
                         std::optional<int> scene);

    void draw_bots_add_window(core::game &game, frame &frame, bool open);

    void draw_bots_buttons(core::game &game, frame &frame,
                           net::session &session_data, const rect &list_box,
                           float buttons_y, bool ready, float opacity,
                           net::bot_info *bot);

    void draw_bots_footer(frame &frame, const net::bot_info *bot,
                          const rect &footer, float opacity, bool ready);

    void draw_bots_list(frame &frame, net::session &session_data,
                        const rect &list_box, bool ready, float opacity);

    void draw_bots_window(core::game &game, frame &frame, bool open);
    void draw_broadcast_modal(core::game &game, frame &frame, bool open);
    void draw_characters(core::game &game, frame &frame, float opacity);

    void draw_expression_button(core::game &game, frame &frame,
                                const chat_row &row);

    void draw_history(core::game &game, frame &frame, float opacity);

    void draw_items_backpack(core::game &game, frame &frame, float opacity);

    void draw_items_give_window(core::game &game, frame &frame, bool open);

    /// Draws the shown item's picture over the stage but under the dialogue box
    /// and the HUD, reading the action row's top from `hud()`.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the picture.
    void draw_items_showcase(core::game &game, frame &frame);

    void draw_history_block(frame &frame, const rect &body,
                            const history_paint &paint,
                            const play::history_line &entry,
                            const history_block &block, float record_top);

    void draw_history_row(frame &frame, const rect &body,
                          const history_paint &paint,
                          const play::history_line &entry,
                          const history_layout_entry &measured, float y);

    void draw_hud(core::game &game, frame &frame);
    void draw_kick_modal(core::game &game, frame &frame, bool open);

    void draw_items_window(core::game &game, frame &frame, bool open);

    void draw_items_editor(core::game &game, frame &frame, bool open);

    void draw_items_remove(core::game &game, frame &frame, bool open);

    void draw_login_modal(core::game &game, frame &frame, bool open,
                          bool focus_input);

    void draw_moderation_notice(core::game &game, frame &frame);
    void draw_options(core::game &game, frame &frame);

    void draw_panel(core::game &game, frame &frame, float opacity, bool &open,
                    std::string_view title, panel_body body);

    void draw_play_dialog(core::game &game, frame &frame);
    void draw_play_menus(core::game &game, frame &frame);
    void draw_play_notices(core::game &game, frame &frame);
    void draw_play_options(core::game &game, frame &frame);
    void draw_play_panels(core::game &game, frame &frame);

    void draw_play_script_window(core::game &game, frame &frame, bool open);

    void draw_play_stage(core::game &game, frame &frame);
    void draw_play_status(core::game &game, frame &frame);

    void draw_player(core::game &game, frame &frame, const play::player &player,
                     float opacity);

    void draw_portrait(core::game &game, frame &frame,
                       const play::player &player, const rect &content,
                       float opacity);

    void draw_preset_button(frame &frame, const play::driver *driver,
                            const chat_row &row);

    void draw_replay_timeline(core::game &game, frame &frame,
                              const rect &dialog_box, float actions_top);

    void draw_role_rows(frame &frame,
                        const std::vector<net::playable_role> &roles,
                        play::room_driver *driver, const rect &list_box,
                        bool ready, float opacity);

    void draw_script_action_button(frame &frame, play::room_driver *driver,
                                   const rect &action_box,
                                   const play::script_entry *selected,
                                   std::string_view playing, bool ready,
                                   float opacity);

    void draw_script_actors(frame &frame);

    void draw_script_add_modal(core::game &game, frame &frame, bool open);

    void draw_script_close_button(frame &frame, const rect &footer, bool ready,
                                  float opacity);

    void draw_script_delete_modal(core::game &game, frame &frame, bool open);

    void draw_script_details_pane(frame &frame, play::room_driver *driver,
                                  const rect &pane,
                                  const play::script_entry *selected,
                                  std::string_view playing, bool ready,
                                  float opacity);

    void draw_script_entries(frame &frame, const rect &list_rows,
                             const scroll_geometry &geometry, bool ready,
                             float opacity);

    void draw_script_list_buttons(frame &frame, const rect &list_box,
                                  float buttons_y,
                                  const play::script_entry *selected,
                                  std::string_view playing, bool ready,
                                  float opacity);

    void draw_script_list_pane(frame &frame, const script_window_boxes &boxes,
                               const play::script_entry *selected, bool ready,
                               float opacity);

    void draw_script_stage(core::game &game, frame &frame,
                           const play::room &room);

    void draw_script_teleport(frame &frame, const rect &details, float top,
                              bool ready, std::string_view playing,
                              float opacity);

    void draw_send_button(core::game &game, frame &frame,
                          const play::driver *driver, const chat_row &row);

    void draw_server(core::game &game, frame &frame, float opacity);

    void draw_server_table(core::game &game, frame &frame, const rect &body,
                           float opacity);

    void draw_tone_button(frame &frame, const chat_row &row);
    void draw_voice_status(core::game &game, frame &frame);
    void handle_add_result(net::session &session_data);
    void measure_hud(core::game &game, frame &frame);
    void reset_hidden_modals(play::room &room);
    void reset_hidden_scrolls(frame &frame);
    void reset_login_state(const panel_flags &flags, bool login_was_open);
    void send_play_chat(core::game &game);
    void stage_script_actors(core::game &game, const play::script_line &line);

    std::uint64_t &notice_cursor();
    [[nodiscard]] const std::uint64_t &notice_cursor() const;
    std::shared_ptr<const std::vector<std::string>> &script_library_options();

    [[nodiscard]] const std::shared_ptr<const std::vector<std::string>> &
    script_library_options() const;

    std::shared_ptr<const std::vector<std::string>> &script_teleport_options();

    [[nodiscard]] const std::shared_ptr<const std::vector<std::string>> &
    script_teleport_options() const;

    typewriter &dialog_typer();
    [[nodiscard]] const typewriter &dialog_typer() const;
    std::vector<play::script_entry> &script_entries();
    [[nodiscard]] const std::vector<play::script_entry> &script_entries() const;
    std::vector<menu_option_row> &menu_rows();
    [[nodiscard]] const std::vector<menu_option_row> &menu_rows() const;
    std::vector<play_notice> &notices();
    [[nodiscard]] const std::vector<play_notice> &notices() const;
    std::string &background_src();
    [[nodiscard]] const std::string &background_src() const;
    std::string &script_selected();
    [[nodiscard]] const std::string &script_selected() const;
    std::string &script_add_choice();
    [[nodiscard]] const std::string &script_add_choice() const;
    std::string &script_playing_name();
    [[nodiscard]] const std::string &script_playing_name() const;
    std::string &script_counts();
    [[nodiscard]] const std::string &script_counts() const;
    std::string &script_background_src();
    [[nodiscard]] const std::string &script_background_src() const;
    std::string &script_feedback();
    [[nodiscard]] const std::string &script_feedback() const;
    std::uint64_t &script_feedback_seen();
    [[nodiscard]] const std::uint64_t &script_feedback_seen() const;
    std::string &voice_status_text();
    [[nodiscard]] const std::string &voice_status_text() const;
    std::string &voice_status_next();
    [[nodiscard]] const std::string &voice_status_next() const;
    std::string &chat();
    [[nodiscard]] const std::string &chat() const;
    std::string &admin_password();
    [[nodiscard]] const std::string &admin_password() const;
    std::string &broadcast_text();
    [[nodiscard]] const std::string &broadcast_text() const;
    std::string &moderation_notice_text();
    [[nodiscard]] const std::string &moderation_notice_text() const;
    std::string &expression_label();
    [[nodiscard]] const std::string &expression_label() const;
    std::string &tone_label();
    [[nodiscard]] const std::string &tone_label() const;
    std::string &send_label();
    [[nodiscard]] const std::string &send_label() const;
    std::string &elided_label();
    [[nodiscard]] const std::string &elided_label() const;
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>> &sprites();

    [[nodiscard]] const std::unordered_map<std::uint32_t,
                                           std::array<stage_image, 2>> &
    sprites() const;

    play_stage_snapshot &stage_snapshot();
    [[nodiscard]] const play_stage_snapshot &stage_snapshot() const;
    std::unordered_map<std::uint32_t, stage_image> &portraits();

    [[nodiscard]] const std::unordered_map<std::uint32_t, stage_image> &
    portraits() const;

    std::unordered_map<std::uint32_t, bot_window_view> &bots_views();

    [[nodiscard]] const std::unordered_map<std::uint32_t, bot_window_view> &
    bots_views() const;

    play_scene_transition &transition();
    [[nodiscard]] const play_scene_transition &transition() const;
    history_layout_view &history_layout();
    [[nodiscard]] const history_layout_view &history_layout() const;
    std::array<play_script_actor, net::max_script_actors> &script_actors();

    [[nodiscard]] const std::array<play_script_actor, net::max_script_actors> &
    script_actors() const;

    std::optional<int> &stage_scene();
    [[nodiscard]] const std::optional<int> &stage_scene() const;
    std::optional<int> &script_teleport();
    [[nodiscard]] const std::optional<int> &script_teleport() const;
    std::uint32_t &script_counts_scenes();
    [[nodiscard]] const std::uint32_t &script_counts_scenes() const;
    std::uint32_t &script_counts_lines();
    [[nodiscard]] const std::uint32_t &script_counts_lines() const;
    float &script_refresh_delay();
    [[nodiscard]] const float &script_refresh_delay() const;
    menu_option_kind &menus_kind();
    [[nodiscard]] const menu_option_kind &menus_kind() const;
    float &menu_rows_width();
    [[nodiscard]] const float &menu_rows_width() const;
    data::tts_tone &tone();
    [[nodiscard]] const data::tts_tone &tone() const;
    std::uint32_t &dialog_generation();
    [[nodiscard]] const std::uint32_t &dialog_generation() const;
    std::uint32_t &history_voice_utterance();
    [[nodiscard]] const std::uint32_t &history_voice_utterance() const;
    std::uint32_t &bots_selected();
    [[nodiscard]] const std::uint32_t &bots_selected() const;
    net::bot_add_reason &bots_denial();
    [[nodiscard]] const net::bot_add_reason &bots_denial() const;
    stage_image &background();
    [[nodiscard]] const stage_image &background() const;
    stage_image &script_background();
    [[nodiscard]] const stage_image &script_background() const;
    fade &history();
    [[nodiscard]] const fade &history() const;
    fade &characters();
    [[nodiscard]] const fade &characters() const;
    fade &server();
    [[nodiscard]] const fade &server() const;
    fade &admin();
    [[nodiscard]] const fade &admin() const;
    fade &admin_login();
    [[nodiscard]] const fade &admin_login() const;
    fade &kick();
    [[nodiscard]] const fade &kick() const;
    fade &bots();
    [[nodiscard]] const fade &bots() const;
    fade &bots_add();
    [[nodiscard]] const fade &bots_add() const;
    fade &broadcast();
    [[nodiscard]] const fade &broadcast() const;
    fade &script();
    [[nodiscard]] const fade &script() const;
    fade &script_add();
    [[nodiscard]] const fade &script_add() const;
    fade &script_delete();
    [[nodiscard]] const fade &script_delete() const;
    fade &items_panel();
    [[nodiscard]] const fade &items_panel() const;
    fade &items_editor_panel();
    [[nodiscard]] const fade &items_editor_panel() const;
    fade &items_remove_panel();
    [[nodiscard]] const fade &items_remove_panel() const;
    fade &menus();
    [[nodiscard]] const fade &menus() const;
    fade &voice_status();
    [[nodiscard]] const fade &voice_status() const;
    fade &moderation_notice();
    [[nodiscard]] const fade &moderation_notice() const;

    /// Seconds the local Search button stays disabled after one search was
    /// submitted; the server enforces its own cooldown independently.
    float &item_search_cooldown();

    [[nodiscard]] const float &item_search_cooldown() const;

    hud_metrics &hud();
    [[nodiscard]] const hud_metrics &hud() const;
    [[nodiscard]] bool history_open() const;
    bool &history_open();
    void close_history_open();
    [[nodiscard]] bool characters_open() const;
    bool &characters_open();
    void close_characters_open();
    [[nodiscard]] bool server_open() const;
    bool &server_open();
    void close_server_open();
    [[nodiscard]] bool admin_open() const;
    bool &admin_open();
    void close_admin_open();
    [[nodiscard]] bool admin_modal_open() const;
    bool &admin_modal_open();
    void close_admin_modal_open();
    [[nodiscard]] bool kick_modal_open() const;
    bool &kick_modal_open();
    void close_kick_modal_open();
    [[nodiscard]] bool bots_open() const;
    bool &bots_open();
    void close_bots_open();
    [[nodiscard]] bool bots_add_open() const;
    bool &bots_add_open();
    void close_bots_add_open();
    [[nodiscard]] bool broadcast_modal_open() const;
    bool &broadcast_modal_open();
    void close_broadcast_modal_open();
    [[nodiscard]] bool script_open() const;
    bool &script_open();
    void close_script_open();
    [[nodiscard]] bool script_add_open() const;
    bool &script_add_open();
    void close_script_add_open();
    [[nodiscard]] bool script_delete_open() const;
    bool &script_delete_open();
    void close_script_delete_open();
    [[nodiscard]] bool items_open() const;
    bool &items_open();
    void close_items_open();
    [[nodiscard]] bool items_editor_open() const;
    bool &items_editor_open();
    void close_items_editor_open();
    [[nodiscard]] bool items_remove_open() const;
    bool &items_remove_open();
    void close_items_remove_open();
    [[nodiscard]] bool items_backpack_open() const;
    bool &items_backpack_open();
    void close_items_backpack_open();
    [[nodiscard]] bool items_backpack_give_open() const;
    bool &items_backpack_give_open();
    void close_items_backpack_give_open();
    play_items_backpack &backpack();
    [[nodiscard]] const play_items_backpack &backpack() const;
    fade &items_backpack_panel();
    [[nodiscard]] const fade &items_backpack_panel() const;
    bool &script_dropdown_open();
    [[nodiscard]] const bool &script_dropdown_open() const;
    bool &script_teleport_dropdown_open();
    [[nodiscard]] const bool &script_teleport_dropdown_open() const;
    [[nodiscard]] bool move_menu_open() const;
    bool &move_menu_open();
    void close_move_menu_open();
    [[nodiscard]] bool stand_menu_open() const;
    bool &stand_menu_open();
    void close_stand_menu_open();
    [[nodiscard]] bool expression_menu_open() const;
    bool &expression_menu_open();
    void close_expression_menu_open();
    [[nodiscard]] bool tone_menu_open() const;
    bool &tone_menu_open();
    void close_tone_menu_open();
    [[nodiscard]] bool preset_menu_open() const;
    bool &preset_menu_open();
    void close_preset_menu_open();
    [[nodiscard]] bool teleport_menu_open() const;
    bool &teleport_menu_open();
    void close_teleport_menu_open();
    bool &timeline_dragging();
    [[nodiscard]] const bool &timeline_dragging() const;
    bool &timeline_was_paused();
    [[nodiscard]] const bool &timeline_was_paused() const;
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
    bool &login_was_open();
    [[nodiscard]] const bool &login_was_open() const;
    bool &hud_measured();
    [[nodiscard]] const bool &hud_measured() const;
    bool &bots_add_pending();
    [[nodiscard]] const bool &bots_add_pending() const;
    std::string &ping_text();
    [[nodiscard]] const std::string &ping_text() const;

  private:
    bool close_script_layers();
    bool close_panel_layers(core::game &game);

    static void draw_replay_pause(core::game &game, frame &frame,
                                  const replay_timeline_layout &layout);

    void draw_replay_meter(core::game &game, frame &frame,
                           const replay_timeline_layout &layout);

    static void draw_replay_clock(core::game &game, frame &frame,
                                  const replay_timeline_layout &layout);

    void draw_hud_top_buttons(core::game &game, frame &frame, bool replay);

    void draw_hud_action_buttons(core::game &game, frame &frame,
                                 const hud_action_rows &rows,
                                 const std::array<float, 7> &lefts,
                                 float first_row_y, bool observer,
                                 bool show_items);

    static kick_modal_layout layout_kick_modal(frame &frame,
                                               const play::room &room);

    void draw_kick_rows(core::game &game, frame &frame, const play::room &room,
                        const kick_modal_layout &layout, bool ready,
                        float opacity);

    void draw_kick_footer(frame &frame, const kick_modal_layout &layout,
                          bool ready, float opacity);

    void draw_character_card(core::game &game, frame &frame,
                             const play::player &player, const rect &card,
                             float opacity);

    void draw_panel_layer(core::game &game, frame &frame,
                          const panel_flags &flags, bool login_was_open);

    void draw_modal_layer(core::game &game, frame &frame,
                          const panel_flags &flags);

    void stop_stale_history_voice(core::game &game);

    float prepare_history_layout(core::game &game, frame &frame, float opacity,
                                 const rect &body, history_paint &paint);

    void draw_chat_controls(core::game &game, frame &frame, const rect &content,
                            float row_top, const chat_row_measure &plan,
                            const chat_row_widths &widths,
                            const chat_row_controls &controls);

    void draw_option_rows(core::game &game, frame &frame, const rect &container,
                          const option_row_layout &layout);

    void begin_play_frame(core::game &game, frame &frame);

    void draw_play_frame_layers(core::game &game, frame &frame, bool blocked,
                                bool script_active);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_VIEW_H
