#ifndef MANO_GAME_UI_PLAY_VIEW_TYPES_H
#define MANO_GAME_UI_PLAY_VIEW_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol_bot_types.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_layout.h"
#include "manotete/game/ui/play_timeline_caption.h"

/// One texture the play stage draws and the size it decoded to.
typedef struct mano_play_stage_image {
    mano_texture_id_t texture;
    float width;
    float height;
} mano_play_stage_image_t;

/// One staged actor of a running script, kept between frames and lines.
typedef struct mano_play_stage_actor {
    char *sprite;
    mano_play_stage_image_t image;
    bool has_previous;
    mano_play_stage_image_t previous;
    float expression_fade;
    float x;
    float target_x;
    float x_velocity;
    float alpha;
    float target_alpha;
    bool humanoid;
    bool previous_humanoid;
} mano_play_stage_actor_t;

/// One standing sprite frozen for a scene transition.
typedef struct mano_play_sprite_snapshot {
    char *path;
    float x;
    float alpha;
    bool humanoid;
} mano_play_sprite_snapshot_t;

typedef struct mano_play_sprite_snapshot_list {
    mano_play_sprite_snapshot_t *items;
    size_t count;
    size_t capacity;
} mano_play_sprite_snapshot_list_t;

/// The stage image and sprites of one frame, kept for a scene switch.
typedef struct mano_play_stage_snapshot {
    bool has_scene;
    int scene;
    char *background;
    mano_play_sprite_snapshot_list_t sprites;
} mano_play_stage_snapshot_t;

typedef enum mano_play_scene_fade {
    MANO_PLAY_SCENE_FADE_NONE = 0,
    MANO_PLAY_SCENE_FADE_IN,
    MANO_PLAY_SCENE_FADE_OUT,
} mano_play_scene_fade_t;

/// The black mask fading around a scene switch; it covers only stage content.
typedef struct mano_play_scene_transition {
    mano_play_scene_fade_t phase;
    float alpha;
    mano_play_stage_snapshot_t outgoing;
} mano_play_scene_transition_t;

/// Seconds a play option menu fades in and out, matched to the scene mask.
#define MANO_PLAY_MENU_FADE_SECONDS 0.35F
#define MANO_PLAY_MENU_FADE_SPEED (1.0F / MANO_PLAY_MENU_FADE_SECONDS)

typedef enum mano_play_menu_option_kind {
    MANO_PLAY_MENU_OPTION_NONE = 0,
    MANO_PLAY_MENU_OPTION_MOVE,
    MANO_PLAY_MENU_OPTION_STAND,
    MANO_PLAY_MENU_OPTION_EXPRESSION,
    MANO_PLAY_MENU_OPTION_TONE,
    MANO_PLAY_MENU_OPTION_PRESET,
    MANO_PLAY_MENU_OPTION_TELEPORT,
} mano_play_menu_option_kind_t;

/// One row of a play option menu, owning its label so it survives a scene
/// change while the menu is fading out.
typedef struct mano_play_menu_option_row {
    char *label;
    mano_widget_id_t id;
    mano_play_menu_option_kind_t kind;
    bool enabled;
    uint32_t value;
    float text_width;
} mano_play_menu_option_row_t;

typedef struct mano_play_menu_option_list {
    mano_play_menu_option_row_t *items;
    size_t count;
    size_t capacity;
} mano_play_menu_option_list_t;

/// Opacity and measured widths of one option menu pass.
typedef struct mano_play_option_row_layout {
    float opacity;
    float row_width;
    float label_width;
} mano_play_option_row_layout_t;

typedef enum mano_play_ui_notice_phase {
    MANO_PLAY_UI_NOTICE_FADE_IN = 0,
    MANO_PLAY_UI_NOTICE_HOLD,
    MANO_PLAY_UI_NOTICE_FADE_OUT,
    MANO_PLAY_UI_NOTICE_DONE,
} mano_play_ui_notice_phase_t;

/// A top-screen notice that glides when an older one leaves.
typedef struct mano_play_ui_notice {
    char *text;
    float alpha;
    float hold;
    bool has_y;
    float y;
    mano_play_ui_notice_phase_t phase;
} mano_play_ui_notice_t;

typedef struct mano_play_ui_notice_list {
    mano_play_ui_notice_t *items;
    size_t count;
    size_t capacity;
} mano_play_ui_notice_list_t;

/// One conversation line kept by a computer player's pane.
typedef struct mano_bot_view_entry {
    uint32_t ordinal;
    mano_bot_entry_kind_t kind;
    char *speaker;
    char *text;
} mano_bot_view_entry_t;

typedef struct mano_bot_view_entry_list {
    mano_bot_view_entry_t *items;
    size_t count;
    size_t capacity;
} mano_bot_view_entry_list_t;

/// One laid-out conversation row.
typedef struct mano_bot_row_layout {
    mano_bot_entry_kind_t kind;
    char *name;
    const char *text;
    uint32_t ordinal;
    float width;
    float text_height;
    float name_height;
    float height;
    float appear_alpha;
    float appear_slide;
} mano_bot_row_layout_t;

typedef struct mano_bot_row_layout_list {
    mano_bot_row_layout_t *items;
    size_t count;
    size_t capacity;
} mano_bot_row_layout_list_t;

/// Counts the seconds since each live line appeared, keyed by ordinal.
typedef struct mano_bot_appear_entry {
    uint32_t ordinal;
    float age;
} mano_bot_appear_entry_t;

typedef struct mano_bot_appear_list {
    mano_bot_appear_entry_t *items;
    size_t count;
    size_t capacity;
} mano_bot_appear_list_t;

/// The conversation pane of one computer player.
typedef struct mano_bot_window_view {
    mano_bot_view_entry_list_t entries;
    int pages;
    bool newest_requested;
    uint64_t entries_revision;
    uint64_t layout_key;
    mano_bot_row_layout_list_t rows;
    bool layout_valid;
    uint32_t newest_seen;
    float maximum_seen;
    float scroll_target;
    float scroll_offset;
    float scroll_velocity;
    mano_bot_appear_list_t appear;
} mano_bot_window_view_t;

typedef struct mano_bot_window_view_entry {
    uint32_t player_id;
    mano_bot_window_view_t view;
} mano_bot_window_view_entry_t;

typedef struct mano_bot_window_view_map {
    mano_bot_window_view_entry_t *items;
    size_t count;
    size_t capacity;
} mano_bot_window_view_map_t;

/// Label widths of the play HUD buttons, measured once per room.
typedef struct mano_play_hud_metrics {
    float back;
    float admin;
    float actions[7];
    float pause[2];
    float actions_top;
} mano_play_hud_metrics_t;

/// Geometry and playback reading of the replay timeline row.
typedef struct mano_play_replay_timeline_layout {
    mano_rect_t row;
    mano_rect_t bar;
    float pause_width;
    float fraction;
    double duration;
} mano_play_replay_timeline_layout_t;

/// Layout of the kick dialog's title, table columns and footer.
typedef struct mano_play_kick_modal_layout {
    float height;
    float list_height;
    float list_y;
    float footer_top;
    size_t listed;
    float rows_height;
    float top;
    mano_rect_t list_box;
    mano_rect_t head;
    mano_rect_t footer;
    float content_width;
    float kick_width;
    float widths[4];
} mano_play_kick_modal_layout_t;

/// One measured text block of a history line.
typedef struct mano_play_history_block {
    char *text;
    char *notice;
    float text_height;
    float height;
    float offset;
    uint32_t utterance;
} mano_play_history_block_t;

typedef struct mano_play_history_block_list {
    mano_play_history_block_t *items;
    size_t count;
    size_t capacity;
} mano_play_history_block_list_t;

/// One measured history line, reused while its source hash is unchanged.
typedef struct mano_play_history_layout_entry {
    uint64_t id;
    uint64_t source_hash;
    float entry_height;
    mano_play_history_block_list_t blocks;
} mano_play_history_layout_entry_t;

typedef struct mano_play_history_layout_entry_list {
    mano_play_history_layout_entry_t *items;
    size_t count;
    size_t capacity;
} mano_play_history_layout_entry_list_t;

/// The measured history and the configuration it was wrapped for.
typedef struct mano_play_history_layout_view {
    float width;
    float scale;
    char *language;
    size_t language_size;
    uint64_t revision;
    mano_play_history_layout_entry_list_t entries;
} mano_play_history_layout_view_t;

/// Typewriter progress of one dialogue line.
typedef mano_typewriter_t mano_play_typewriter_t;

/// The item management window, its editor and its delete confirmation.
typedef struct mano_items_admin_state {
    mano_fade_t items;
    mano_fade_t editor;
    mano_fade_t remove;
    bool items_open;
    bool editor_open;
    bool remove_open;
    bool editing;
    mano_item_definition_t draft;
    bool has_draft;
    mano_text_buffer_t name;
    mano_text_buffer_t description;
    mano_text_buffer_t image_name;
    uint64_t image_sequence;
    mano_text_buffer_t editor_error;
    bool submitted;
    uint64_t result_sequence;
    uint32_t remove_id;
    mano_text_buffer_t remove_name;
    mano_text_buffer_t feedback;
    uint64_t feedback_seen;
    mano_text_list_t location_labels;
    mano_item_location_t *location_values;
    size_t location_count;
    size_t location_capacity;
    bool location_open;
    bool has_location_selected;
    size_t location_selected;
} mano_items_admin_state_t;

typedef struct mano_play_items_header_paint {
    float opacity;
    float add_width;
} mano_play_items_header_paint_t;

typedef struct mano_play_items_row_paint {
    float edit_width;
    float opacity;
} mano_play_items_row_paint_t;

typedef enum mano_play_items_row_action {
    MANO_PLAY_ITEMS_ROW_NONE = 0,
    MANO_PLAY_ITEMS_ROW_EDIT,
    MANO_PLAY_ITEMS_ROW_REMOVE,
} mano_play_items_row_action_t;

/// The play screen's backpack panel and Give target window.
typedef struct mano_play_items_backpack_state {
    mano_fade_t panel;
    mano_fade_t give;
    mano_fade_t detail;
    bool open;
    bool give_open;
    uint32_t selected;
    uint32_t shown;
    float strip_target;
    float strip_offset;
    float strip_velocity;
} mano_play_items_backpack_state_t;

typedef struct mano_play_items_detail_step {
    float delta;
    uint32_t target;
} mano_play_items_detail_step_t;

/// One expression-image pair slot keyed by player id.
typedef struct mano_play_sprite_slot {
    uint32_t player_id;
    mano_play_stage_image_t images[2];
} mano_play_sprite_slot_t;

/// The stage state owned by the play view.
typedef struct mano_play_stage_state {
    mano_text_buffer_t background_src;
    mano_text_buffer_t script_background_src;
    // Sprite slots indexed by player id; two entries per player hold the
    // outgoing and incoming expression images.
    mano_play_sprite_slot_t *sprites;
    size_t sprite_count;
    size_t sprite_capacity;

    struct mano_play_portrait_slot {
        uint32_t player_id;
        mano_play_stage_image_t image;
    } *portraits;

    size_t portrait_count;
    size_t portrait_capacity;
    mano_play_stage_snapshot_t stage_snapshot;
    mano_play_scene_transition_t transition;
    mano_play_stage_actor_t script_actors[MANO_MAX_SCRIPT_ACTORS];
    bool has_stage_scene;
    int stage_scene;
    bool has_shown_scene;
    int shown_scene;
    mano_play_stage_image_t background;
    mano_play_stage_image_t script_background;
    mano_play_hud_metrics_t hud;
    bool hud_measured;
} mano_play_stage_state_t;

/// The bots window state owned by the play view.
typedef struct mano_play_bots_view_state {
    mano_bot_window_view_map_t views;
    uint32_t selected;
    mano_bot_add_reason_t denial;
    bool add_pending;
} mano_play_bots_view_state_t;

/// The history panel state owned by the play view.
typedef struct mano_play_history_view_state {
    mano_play_history_layout_view_t layout;
    uint32_t voice_utterance;
    mano_fade_t fade;
    bool open;
} mano_play_history_view_state_t;

/// The top notice stack state owned by the play view.
typedef struct mano_play_notices_view_state {
    uint64_t cursor;
    mano_play_ui_notice_list_t notices;
} mano_play_notices_view_state_t;

/// The play-script window state owned by the play view.
typedef struct mano_play_script_panel_state {
    mano_text_list_t library_options;
    mano_text_list_t teleport_options;
    mano_play_script_entry_list_t entries;
    mano_text_buffer_t selected;
    mano_text_buffer_t add_choice;
    mano_text_buffer_t playing_name;
    mano_text_buffer_t counts;
    mano_text_buffer_t feedback;
    uint64_t feedback_seen;
    mano_text_buffer_t voice_status_text;
    mano_text_buffer_t voice_status_next;
    bool has_teleport;
    int teleport;
    uint32_t counts_scenes;
    uint32_t counts_lines;
    float refresh_delay;
    mano_fade_t fade;
    mano_fade_t add;
    mano_fade_t remove;
    mano_fade_t voice_status;
    bool open;
    bool add_open;
    bool remove_open;
    bool dropdown_open;
    bool teleport_dropdown_open;
    bool entries_valid;
    bool teleport_built;
    bool stage_live;
    bool was_active;
    bool voice_status_swapping;
} mano_play_script_panel_state_t;

/// The long option menus state owned by the play view.
typedef struct mano_play_menus_state {
    mano_play_menu_option_list_t rows;
    mano_play_menu_option_kind_t kind;
    float rows_width;
    mano_fade_t fade;
    bool move_open;
    bool stand_open;
    bool expression_open;
    bool tone_open;
    bool preset_open;
    bool teleport_open;
} mano_play_menus_state_t;

/// Arguments carried by the deferred return-to-menu confirmation popup; the
/// popup runs inside the same frame after the draw call returns.
typedef struct mano_play_confirmation_popup {
    struct mano_game *game;
    struct mano_frame *frame;
    bool interactive;
} mano_play_confirmation_popup_t;

/// All state owned by one play view. The handle in `play_view.h` keeps this
/// block alive and the play modules operate on the borrowed block.
typedef struct mano_play_view_state {
    mano_play_stage_state_t stage;
    mano_play_bots_view_state_t bots_view;
    mano_play_history_view_state_t history_view;
    mano_play_notices_view_state_t notices_view;
    mano_play_script_panel_state_t script_panel;
    mano_play_menus_state_t menus;
    mano_items_admin_state_t items_admin;
    mano_play_items_backpack_state_t backpack;
    mano_play_typewriter_t dialog_typer;
    mano_play_timeline_caption_t timeline_caption;
    mano_text_buffer_t chat;
    mano_text_buffer_t admin_password;
    mano_text_buffer_t broadcast_text;
    mano_text_buffer_t moderation_notice_text;
    mano_text_buffer_t expression_label;
    mano_text_buffer_t tone_label;
    mano_text_buffer_t send_label;
    mano_text_buffer_t elided_label;
    mano_tts_tone_t tone;
    uint32_t dialog_generation;
    mano_fade_t characters;
    mano_fade_t server;
    mano_fade_t admin;
    mano_fade_t admin_login;
    mano_fade_t kick;
    mano_fade_t bots;
    mano_fade_t bots_add;
    mano_fade_t broadcast;
    mano_fade_t moderation_notice;
    float item_search_cooldown;
    bool characters_open;
    bool server_open;
    bool admin_open;
    bool admin_modal_open;
    bool kick_modal_open;
    bool bots_open;
    bool bots_add_open;
    bool broadcast_modal_open;
    bool timeline_dragging;
    bool timeline_was_paused;
    bool login_was_open;
    mano_play_confirmation_popup_t confirmation_popup;
    mano_text_buffer_t ping_text;
} mano_play_view_state_t;

#endif // MANO_GAME_UI_PLAY_VIEW_TYPES_H
