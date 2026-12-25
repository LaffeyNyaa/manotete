#include <algorithm>
#include <memory>
#include <string>

#include "manotete/game/core/game.h"
#include "manotete/game/play/layers.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/play_bots_view.h"
#include "manotete/game/ui/play_history_view.h"
#include "manotete/game/ui/play_menus.h"
#include "manotete/game/ui/play_notices_view.h"
#include "manotete/game/ui/play_script_panel.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_stage.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
struct play_view::impl {
    play_stage stage;
    play_bots_view bots_view;
    play_history_view history_view;
    play_notices_view notices_view;
    play_script_panel script_panel;
    play_menus menu_view;
    items_admin_state items_admin;
    play_items_backpack backpack;
    typewriter dialog_typer;
    std::string chat;
    std::string admin_password;
    std::string broadcast_text;
    std::string moderation_notice_text;
    std::string expression_label;
    std::string tone_label;
    std::string send_label;
    std::string elided_label;
    data::tts_tone tone = data::tts_tone::Default;
    std::uint32_t dialog_generation = 0;
    fade characters{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade server{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade admin{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade admin_login{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade kick{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade bots{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade bots_add{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade broadcast{.current = 0.0F, .target = 0.0F, .speed = 8.0F};
    fade moderation_notice{.current = 0.0F, .target = 0.0F, .speed = 6.0F};
    float item_search_cooldown = 0.0F;
    bool characters_open = false;
    bool server_open = false;
    bool admin_open = false;
    bool admin_modal_open = false;
    bool kick_modal_open = false;
    bool bots_open = false;
    bool bots_add_open = false;
    bool broadcast_modal_open = false;
    bool timeline_dragging = false;
    bool timeline_was_paused = false;
    bool login_was_open = false;
    std::string ping_text;
};

play_view::play_view() : impl_(std::make_unique<impl>()) {}

play_view::~play_view() = default;

namespace {
using sprite_map =
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>>;

using portrait_map = std::unordered_map<std::uint32_t, stage_image>;
using bot_window_map = std::unordered_map<std::uint32_t, bot_window_view>;

using script_actor_array =
    std::array<play_script_actor, net::max_script_actors>;
} // namespace

play_stage &play_view::stage() { return impl_->stage; }

const play_stage &play_view::stage() const { return impl_->stage; }

play_bots_view &play_view::bots_view() { return impl_->bots_view; }

const play_bots_view &play_view::bots_view() const { return impl_->bots_view; }

play_history_view &play_view::history_view() { return impl_->history_view; }

const play_history_view &play_view::history_view() const {
    return impl_->history_view;
}

play_notices_view &play_view::notices_view() { return impl_->notices_view; }

const play_notices_view &play_view::notices_view() const {
    return impl_->notices_view;
}

play_script_panel &play_view::script_panel() { return impl_->script_panel; }

const play_script_panel &play_view::script_panel() const {
    return impl_->script_panel;
}

play_menus &play_view::menu_view() { return impl_->menu_view; }

const play_menus &play_view::menu_view() const { return impl_->menu_view; }

items_admin_state &play_view::items_admin() { return impl_->items_admin; }

const items_admin_state &play_view::items_admin() const {
    return impl_->items_admin;
}

std::uint64_t &play_view::notice_cursor() {
    return impl_->notices_view.notice_cursor();
}

const std::uint64_t &play_view::notice_cursor() const {
    return impl_->notices_view.notice_cursor();
}

std::shared_ptr<const std::vector<std::string>> &
play_view::script_library_options() {
    return impl_->script_panel.script_library_options();
}

const std::shared_ptr<const std::vector<std::string>> &
play_view::script_library_options() const {
    return impl_->script_panel.script_library_options();
}

std::shared_ptr<const std::vector<std::string>> &
play_view::script_teleport_options() {
    return impl_->script_panel.script_teleport_options();
}

const std::shared_ptr<const std::vector<std::string>> &
play_view::script_teleport_options() const {
    return impl_->script_panel.script_teleport_options();
}

typewriter &play_view::dialog_typer() { return impl_->dialog_typer; }

const typewriter &play_view::dialog_typer() const {
    return impl_->dialog_typer;
}

std::vector<play::script_entry> &play_view::script_entries() {
    return impl_->script_panel.script_entries();
}

const std::vector<play::script_entry> &play_view::script_entries() const {
    return impl_->script_panel.script_entries();
}

std::vector<menu_option_row> &play_view::menu_rows() {
    return impl_->menu_view.menu_rows();
}

const std::vector<menu_option_row> &play_view::menu_rows() const {
    return impl_->menu_view.menu_rows();
}

std::vector<play_notice> &play_view::notices() {
    return impl_->notices_view.notices();
}

const std::vector<play_notice> &play_view::notices() const {
    return impl_->notices_view.notices();
}

std::string &play_view::background_src() {
    return impl_->stage.background_src();
}

const std::string &play_view::background_src() const {
    return impl_->stage.background_src();
}

std::string &play_view::script_selected() {
    return impl_->script_panel.script_selected();
}

const std::string &play_view::script_selected() const {
    return impl_->script_panel.script_selected();
}

std::string &play_view::script_add_choice() {
    return impl_->script_panel.script_add_choice();
}

const std::string &play_view::script_add_choice() const {
    return impl_->script_panel.script_add_choice();
}

std::string &play_view::script_playing_name() {
    return impl_->script_panel.script_playing_name();
}

const std::string &play_view::script_playing_name() const {
    return impl_->script_panel.script_playing_name();
}

std::string &play_view::script_counts() {
    return impl_->script_panel.script_counts();
}

const std::string &play_view::script_counts() const {
    return impl_->script_panel.script_counts();
}

std::string &play_view::script_background_src() {
    return impl_->stage.script_background_src();
}

const std::string &play_view::script_background_src() const {
    return impl_->stage.script_background_src();
}

std::string &play_view::script_feedback() {
    return impl_->script_panel.script_feedback();
}

const std::string &play_view::script_feedback() const {
    return impl_->script_panel.script_feedback();
}

std::uint64_t &play_view::script_feedback_seen() {
    return impl_->script_panel.script_feedback_seen();
}

const std::uint64_t &play_view::script_feedback_seen() const {
    return impl_->script_panel.script_feedback_seen();
}

std::string &play_view::voice_status_text() {
    return impl_->script_panel.voice_status_text();
}

const std::string &play_view::voice_status_text() const {
    return impl_->script_panel.voice_status_text();
}

std::string &play_view::voice_status_next() {
    return impl_->script_panel.voice_status_next();
}

const std::string &play_view::voice_status_next() const {
    return impl_->script_panel.voice_status_next();
}

std::string &play_view::chat() { return impl_->chat; }

const std::string &play_view::chat() const { return impl_->chat; }

std::string &play_view::admin_password() { return impl_->admin_password; }

const std::string &play_view::admin_password() const {
    return impl_->admin_password;
}

std::string &play_view::broadcast_text() { return impl_->broadcast_text; }

const std::string &play_view::broadcast_text() const {
    return impl_->broadcast_text;
}

std::string &play_view::moderation_notice_text() {
    return impl_->moderation_notice_text;
}

const std::string &play_view::moderation_notice_text() const {
    return impl_->moderation_notice_text;
}

std::string &play_view::expression_label() { return impl_->expression_label; }

const std::string &play_view::expression_label() const {
    return impl_->expression_label;
}

std::string &play_view::tone_label() { return impl_->tone_label; }

const std::string &play_view::tone_label() const { return impl_->tone_label; }

std::string &play_view::send_label() { return impl_->send_label; }

const std::string &play_view::send_label() const { return impl_->send_label; }

std::string &play_view::elided_label() { return impl_->elided_label; }

const std::string &play_view::elided_label() const {
    return impl_->elided_label;
}

sprite_map &play_view::sprites() { return impl_->stage.sprites(); }

const sprite_map &play_view::sprites() const { return impl_->stage.sprites(); }

play_stage_snapshot &play_view::stage_snapshot() {
    return impl_->stage.stage_snapshot();
}

const play_stage_snapshot &play_view::stage_snapshot() const {
    return impl_->stage.stage_snapshot();
}

portrait_map &play_view::portraits() { return impl_->stage.portraits(); }

const portrait_map &play_view::portraits() const {
    return impl_->stage.portraits();
}

bot_window_map &play_view::bots_views() {
    return impl_->bots_view.bots_views();
}

const bot_window_map &play_view::bots_views() const {
    return impl_->bots_view.bots_views();
}

play_scene_transition &play_view::transition() {
    return impl_->stage.transition();
}

const play_scene_transition &play_view::transition() const {
    return impl_->stage.transition();
}

history_layout_view &play_view::history_layout() {
    return impl_->history_view.history_layout();
}

const history_layout_view &play_view::history_layout() const {
    return impl_->history_view.history_layout();
}

script_actor_array &play_view::script_actors() {
    return impl_->stage.script_actors();
}

const script_actor_array &play_view::script_actors() const {
    return impl_->stage.script_actors();
}

std::optional<int> &play_view::stage_scene() {
    return impl_->stage.stage_scene();
}

const std::optional<int> &play_view::stage_scene() const {
    return impl_->stage.stage_scene();
}

std::optional<int> &play_view::script_teleport() {
    return impl_->script_panel.script_teleport();
}

const std::optional<int> &play_view::script_teleport() const {
    return impl_->script_panel.script_teleport();
}

std::uint32_t &play_view::script_counts_scenes() {
    return impl_->script_panel.script_counts_scenes();
}

const std::uint32_t &play_view::script_counts_scenes() const {
    return impl_->script_panel.script_counts_scenes();
}

std::uint32_t &play_view::script_counts_lines() {
    return impl_->script_panel.script_counts_lines();
}

const std::uint32_t &play_view::script_counts_lines() const {
    return impl_->script_panel.script_counts_lines();
}

float &play_view::script_refresh_delay() {
    return impl_->script_panel.script_refresh_delay();
}

const float &play_view::script_refresh_delay() const {
    return impl_->script_panel.script_refresh_delay();
}

menu_option_kind &play_view::menus_kind() {
    return impl_->menu_view.menus_kind();
}

const menu_option_kind &play_view::menus_kind() const {
    return impl_->menu_view.menus_kind();
}

float &play_view::menu_rows_width() {
    return impl_->menu_view.menu_rows_width();
}

const float &play_view::menu_rows_width() const {
    return impl_->menu_view.menu_rows_width();
}

data::tts_tone &play_view::tone() { return impl_->tone; }

const data::tts_tone &play_view::tone() const { return impl_->tone; }

std::uint32_t &play_view::dialog_generation() {
    return impl_->dialog_generation;
}

const std::uint32_t &play_view::dialog_generation() const {
    return impl_->dialog_generation;
}

std::uint32_t &play_view::history_voice_utterance() {
    return impl_->history_view.history_voice_utterance();
}

const std::uint32_t &play_view::history_voice_utterance() const {
    return impl_->history_view.history_voice_utterance();
}

std::uint32_t &play_view::bots_selected() {
    return impl_->bots_view.bots_selected();
}

const std::uint32_t &play_view::bots_selected() const {
    return impl_->bots_view.bots_selected();
}

net::bot_add_reason &play_view::bots_denial() {
    return impl_->bots_view.bots_denial();
}

const net::bot_add_reason &play_view::bots_denial() const {
    return impl_->bots_view.bots_denial();
}

stage_image &play_view::background() { return impl_->stage.background(); }

const stage_image &play_view::background() const {
    return impl_->stage.background();
}

stage_image &play_view::script_background() {
    return impl_->stage.script_background();
}

const stage_image &play_view::script_background() const {
    return impl_->stage.script_background();
}

fade &play_view::history() { return impl_->history_view.history(); }

const fade &play_view::history() const { return impl_->history_view.history(); }

fade &play_view::characters() { return impl_->characters; }

const fade &play_view::characters() const { return impl_->characters; }

fade &play_view::server() { return impl_->server; }

const fade &play_view::server() const { return impl_->server; }

fade &play_view::admin() { return impl_->admin; }

const fade &play_view::admin() const { return impl_->admin; }

fade &play_view::admin_login() { return impl_->admin_login; }

const fade &play_view::admin_login() const { return impl_->admin_login; }

fade &play_view::kick() { return impl_->kick; }

const fade &play_view::kick() const { return impl_->kick; }

fade &play_view::bots() { return impl_->bots; }

const fade &play_view::bots() const { return impl_->bots; }

fade &play_view::bots_add() { return impl_->bots_add; }

const fade &play_view::bots_add() const { return impl_->bots_add; }

fade &play_view::broadcast() { return impl_->broadcast; }

const fade &play_view::broadcast() const { return impl_->broadcast; }

fade &play_view::script() { return impl_->script_panel.script(); }

const fade &play_view::script() const { return impl_->script_panel.script(); }

fade &play_view::script_add() { return impl_->script_panel.script_add(); }

const fade &play_view::script_add() const {
    return impl_->script_panel.script_add();
}

fade &play_view::script_delete() { return impl_->script_panel.script_delete(); }

const fade &play_view::script_delete() const {
    return impl_->script_panel.script_delete();
}

fade &play_view::items_panel() { return impl_->items_admin.items; }

const fade &play_view::items_panel() const { return impl_->items_admin.items; }

fade &play_view::items_editor_panel() { return impl_->items_admin.editor; }

const fade &play_view::items_editor_panel() const {
    return impl_->items_admin.editor;
}

fade &play_view::items_remove_panel() { return impl_->items_admin.remove; }

const fade &play_view::items_remove_panel() const {
    return impl_->items_admin.remove;
}

fade &play_view::menus() { return impl_->menu_view.menus(); }

const fade &play_view::menus() const { return impl_->menu_view.menus(); }

fade &play_view::voice_status() { return impl_->script_panel.voice_status(); }

const fade &play_view::voice_status() const {
    return impl_->script_panel.voice_status();
}

fade &play_view::moderation_notice() { return impl_->moderation_notice; }

const fade &play_view::moderation_notice() const {
    return impl_->moderation_notice;
}

float &play_view::item_search_cooldown() { return impl_->item_search_cooldown; }

const float &play_view::item_search_cooldown() const {
    return impl_->item_search_cooldown;
}

hud_metrics &play_view::hud() { return impl_->stage.hud(); }

const hud_metrics &play_view::hud() const { return impl_->stage.hud(); }

bool &play_view::script_dropdown_open() {
    return impl_->script_panel.script_dropdown_open();
}

const bool &play_view::script_dropdown_open() const {
    return impl_->script_panel.script_dropdown_open();
}

bool &play_view::script_teleport_dropdown_open() {
    return impl_->script_panel.script_teleport_dropdown_open();
}

const bool &play_view::script_teleport_dropdown_open() const {
    return impl_->script_panel.script_teleport_dropdown_open();
}

bool &play_view::timeline_dragging() { return impl_->timeline_dragging; }

const bool &play_view::timeline_dragging() const {
    return impl_->timeline_dragging;
}

bool &play_view::timeline_was_paused() { return impl_->timeline_was_paused; }

const bool &play_view::timeline_was_paused() const {
    return impl_->timeline_was_paused;
}

bool &play_view::script_entries_valid() {
    return impl_->script_panel.script_entries_valid();
}

const bool &play_view::script_entries_valid() const {
    return impl_->script_panel.script_entries_valid();
}

bool &play_view::script_teleport_built() {
    return impl_->script_panel.script_teleport_built();
}

const bool &play_view::script_teleport_built() const {
    return impl_->script_panel.script_teleport_built();
}

bool &play_view::script_stage_live() {
    return impl_->script_panel.script_stage_live();
}

const bool &play_view::script_stage_live() const {
    return impl_->script_panel.script_stage_live();
}

bool &play_view::script_was_active() {
    return impl_->script_panel.script_was_active();
}

const bool &play_view::script_was_active() const {
    return impl_->script_panel.script_was_active();
}

bool &play_view::voice_status_swapping() {
    return impl_->script_panel.voice_status_swapping();
}

const bool &play_view::voice_status_swapping() const {
    return impl_->script_panel.voice_status_swapping();
}

bool &play_view::login_was_open() { return impl_->login_was_open; }

const bool &play_view::login_was_open() const { return impl_->login_was_open; }

bool &play_view::hud_measured() { return impl_->stage.hud_measured(); }

const bool &play_view::hud_measured() const {
    return impl_->stage.hud_measured();
}

bool &play_view::bots_add_pending() {
    return impl_->bots_view.bots_add_pending();
}

const bool &play_view::bots_add_pending() const {
    return impl_->bots_view.bots_add_pending();
}

std::string &play_view::ping_text() { return impl_->ping_text; }

const std::string &play_view::ping_text() const { return impl_->ping_text; }

bool play_view::history_open() const {
    return impl_->history_view.history_open();
}

bool &play_view::history_open() { return impl_->history_view.history_open(); }

void play_view::close_history_open() {
    impl_->history_view.history_open() = false;
}

bool play_view::characters_open() const { return impl_->characters_open; }

bool &play_view::characters_open() { return impl_->characters_open; }

void play_view::close_characters_open() { impl_->characters_open = false; }

bool play_view::server_open() const { return impl_->server_open; }

bool &play_view::server_open() { return impl_->server_open; }

void play_view::close_server_open() { impl_->server_open = false; }

bool play_view::admin_open() const { return impl_->admin_open; }

bool &play_view::admin_open() { return impl_->admin_open; }

void play_view::close_admin_open() { impl_->admin_open = false; }

bool play_view::admin_modal_open() const { return impl_->admin_modal_open; }

bool &play_view::admin_modal_open() { return impl_->admin_modal_open; }

void play_view::close_admin_modal_open() { impl_->admin_modal_open = false; }

bool play_view::kick_modal_open() const { return impl_->kick_modal_open; }

bool &play_view::kick_modal_open() { return impl_->kick_modal_open; }

void play_view::close_kick_modal_open() { impl_->kick_modal_open = false; }

bool play_view::bots_open() const { return impl_->bots_open; }

bool &play_view::bots_open() { return impl_->bots_open; }

void play_view::close_bots_open() { impl_->bots_open = false; }

bool play_view::bots_add_open() const { return impl_->bots_add_open; }

bool &play_view::bots_add_open() { return impl_->bots_add_open; }

void play_view::close_bots_add_open() { impl_->bots_add_open = false; }

bool play_view::broadcast_modal_open() const {
    return impl_->broadcast_modal_open;
}

bool &play_view::broadcast_modal_open() { return impl_->broadcast_modal_open; }

void play_view::close_broadcast_modal_open() {
    impl_->broadcast_modal_open = false;
}

bool play_view::script_open() const {
    return impl_->script_panel.script_open();
}

bool &play_view::script_open() { return impl_->script_panel.script_open(); }

void play_view::close_script_open() {
    impl_->script_panel.script_open() = false;
}

bool play_view::script_add_open() const {
    return impl_->script_panel.script_add_open();
}

bool &play_view::script_add_open() {
    return impl_->script_panel.script_add_open();
}

void play_view::close_script_add_open() {
    impl_->script_panel.script_add_open() = false;
}

bool play_view::script_delete_open() const {
    return impl_->script_panel.script_delete_open();
}

bool &play_view::script_delete_open() {
    return impl_->script_panel.script_delete_open();
}

void play_view::close_script_delete_open() {
    impl_->script_panel.script_delete_open() = false;
}

bool play_view::items_open() const { return impl_->items_admin.items_open; }

bool &play_view::items_open() { return impl_->items_admin.items_open; }

void play_view::close_items_open() { impl_->items_admin.items_open = false; }

bool play_view::items_editor_open() const {
    return impl_->items_admin.editor_open;
}

bool &play_view::items_editor_open() { return impl_->items_admin.editor_open; }

void play_view::close_items_editor_open() {
    impl_->items_admin.editor_open = false;
}

bool play_view::items_remove_open() const {
    return impl_->items_admin.remove_open;
}

bool &play_view::items_remove_open() { return impl_->items_admin.remove_open; }

void play_view::close_items_remove_open() {
    impl_->items_admin.remove_open = false;
}

bool play_view::items_backpack_open() const { return impl_->backpack.open(); }

bool &play_view::items_backpack_open() { return impl_->backpack.open(); }

void play_view::close_items_backpack_open() { impl_->backpack.close(); }

bool play_view::items_backpack_give_open() const {
    return impl_->backpack.give_open();
}

bool &play_view::items_backpack_give_open() {
    return impl_->backpack.give_open();
}

void play_view::close_items_backpack_give_open() {
    impl_->backpack.close_give();
}

play_items_backpack &play_view::backpack() { return impl_->backpack; }

const play_items_backpack &play_view::backpack() const {
    return impl_->backpack;
}

fade &play_view::items_backpack_panel() { return impl_->backpack.panel(); }

const fade &play_view::items_backpack_panel() const {
    return impl_->backpack.panel();
}

bool play_view::move_menu_open() const {
    return impl_->menu_view.move_menu_open();
}

bool &play_view::move_menu_open() { return impl_->menu_view.move_menu_open(); }

void play_view::close_move_menu_open() {
    impl_->menu_view.move_menu_open() = false;
}

bool play_view::stand_menu_open() const {
    return impl_->menu_view.stand_menu_open();
}

bool &play_view::stand_menu_open() {
    return impl_->menu_view.stand_menu_open();
}

void play_view::close_stand_menu_open() {
    impl_->menu_view.stand_menu_open() = false;
}

bool play_view::expression_menu_open() const {
    return impl_->menu_view.expression_menu_open();
}

bool &play_view::expression_menu_open() {
    return impl_->menu_view.expression_menu_open();
}

void play_view::close_expression_menu_open() {
    impl_->menu_view.expression_menu_open() = false;
}

bool play_view::tone_menu_open() const {
    return impl_->menu_view.tone_menu_open();
}

bool &play_view::tone_menu_open() { return impl_->menu_view.tone_menu_open(); }

void play_view::close_tone_menu_open() {
    impl_->menu_view.tone_menu_open() = false;
}

bool play_view::preset_menu_open() const {
    return impl_->menu_view.preset_menu_open();
}

bool &play_view::preset_menu_open() {
    return impl_->menu_view.preset_menu_open();
}

void play_view::close_preset_menu_open() {
    impl_->menu_view.preset_menu_open() = false;
}

bool play_view::teleport_menu_open() const {
    return impl_->menu_view.teleport_menu_open();
}

bool &play_view::teleport_menu_open() {
    return impl_->menu_view.teleport_menu_open();
}

void play_view::close_teleport_menu_open() {
    impl_->menu_view.teleport_menu_open() = false;
}

void play_view::update(float dt) {
    stage().advance_script_actors(dt);

    impl_->item_search_cooldown =
        std::max(0.0F, impl_->item_search_cooldown - dt);
}
} // namespace manotete::game::ui
