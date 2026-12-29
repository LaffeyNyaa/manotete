#ifndef MANO_GAME_UI_PLAY_SHARED_H
#define MANO_GAME_UI_PLAY_SHARED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_play_view mano_play_view_t;
typedef struct mano_bot_info mano_bot_info_t;

/// The colors the main game adds on top of the theme.
extern const mano_color_t mano_play_stage_fill;

extern const mano_color_t mano_play_overlay_dim;
extern const mano_color_t mano_play_modal_dim;
extern const mano_color_t mano_play_chat_divider;

/// Longest chat line that may be sent, in code points.
#define MANO_PLAY_CHAT_MAX_CHARACTERS 60U

#define MANO_BOTS_TEXT_PADDING 12.0F
#define MANO_PLAY_MODAL_MARGIN 18.0F
#define MANO_BOTS_NO_ORDINAL 0xFFFFFFFFU
#define MANO_BOTS_APPEAR_FADE_SECONDS 0.25F
#define MANO_BOTS_APPEAR_SLIDE 8.0F
#define MANO_BOTS_APPEAR_SECONDS 0.6F
#define MANO_BOTS_VIEW_LIMIT 2000U
#define MANO_BOTS_SPRING_OMEGA MANO_PLAY_STAGE_SPRITE_SLIDE_OMEGA

/// Starts a key that folds everything a cached label depends on.
uint64_t mano_play_label_key_seed(void);

uint64_t mano_play_label_key_value(uint64_t key, uint64_t value);
uint64_t mano_play_label_key_text(uint64_t key, const char *text, size_t size);

/// Replaces `text` with a copy of `value`; realloc failures leave `text`
/// unchanged. An empty `value` frees the block.
mano_status_t mano_play_text_set(mano_text_buffer_t *text, const char *value,
                                 size_t size);

void mano_play_text_clear(mano_text_buffer_t *text);
void mano_play_text_release(mano_text_buffer_t *text);

/// @return The borrowed NUL-terminated text, or "" when empty.
const char *mano_play_text_cstr(const mano_text_buffer_t *text);

/// Formats the localized template named by `key` into `text`.
mano_status_t mano_play_text_format(mano_text_buffer_t *text, const char *key,
                                    ...);

/// @return The localized text of `key`, borrowed from the locale, or "".
const char *mano_play_tr(const char *key);

/// The linear opacity approach shared by every fading view.
void mano_play_fade_sync(mano_fade_t *fade, bool open);

float mano_play_fade_advance(mano_fade_t *fade, float delta);
bool mano_play_fade_visible(const mano_fade_t *fade);
bool mano_play_fade_revealed(const mano_fade_t *fade);
void mano_play_fade_reset(mano_fade_t *fade);

/// The area a play panel draws into, below the page header.
mano_rect_t mano_play_overlay_body(const mano_frame_t *frame);

/// Width a button needs for `label`, with the standard padding and border.
float mano_play_button_width(mano_frame_t *frame, const char *label,
                             size_t size);

/// Draws one line of text, returning the height it occupied.
float mano_play_label(mano_frame_t *frame, mano_rect_t box, const char *text,
                      size_t size, int font_size, mano_color_t tint,
                      mano_text_align_t align);

/// Draws one single line shortened with an ellipsis to fit `box`.
float mano_play_label_elided(mano_frame_t *frame, mano_rect_t box,
                             const char *text, size_t size, int font_size,
                             mano_color_t tint, mano_text_align_t align);

/// Draws the 1dp black offset copy behind text over uncontrolled footage.
void mano_play_text_shadow(mano_frame_t *frame, const char *text, size_t size,
                           mano_rect_t box, const mano_text_style_t *style,
                           float alpha);

/// Paints the inset fill and border shared by framed panes.
void mano_play_pane_face(mano_frame_t *frame, mano_rect_t pane, float opacity);

/// Draws one selectable list row and reports its press.
bool mano_play_row_face(mano_frame_t *frame, mano_widget_id_t id,
                        mano_rect_t box, bool enabled, bool selected,
                        float opacity);

/// Draws an empty-state message and returns the bottom edge of its text.
float mano_play_empty_state(mano_frame_t *frame, mano_rect_t body,
                            const char *text, size_t size, float opacity);

/// Resets a closed scroll region only once its fade has left the screen.
void mano_play_scroll_reset_when_hidden(mano_frame_t *frame,
                                        const mano_fade_t *fade, bool open,
                                        mano_widget_id_t id);

/// Shortens `text` to fit `width`, returning a caller-owned NUL-terminated
/// block through `out` on OK.
mano_status_t mano_play_elided(mano_frame_t *frame, const char *text,
                               size_t size, int font_size, float width,
                               char **out);

/// A style that only carries the size labels are measured with.
mano_text_style_t mano_play_measure_style(int size);

/// Upward distance a conversation row still sits `age` seconds into its appear
/// animation, and its remaining fade-in opacity.
float mano_bots_appear_offset(float age);

float mano_bots_appear_alpha(float age);

/// Whether an open panel, modal or menu hides the hud over the scene.
bool mano_play_chat_blocked(const mano_play_view_t *state);

bool mano_play_layers_visible(const mano_play_view_t *state);
bool mano_play_menu_open(const mano_play_view_t *state);

/// Role queries shared by the panels, kick list and people counts.
bool mano_play_room_role(const mano_play_player_t *player);

bool mano_play_observer_role(const mano_play_player_t *player);
bool mano_play_listed_player(const mano_play_player_t *player);

bool mano_play_present_character(const mano_play_room_t *room,
                                 const mano_play_player_t *player);

/// The character and player names a list row displays.
const char *mano_play_display_character_name(const mano_play_player_t *player);

const char *mano_play_display_player_name(const mano_play_player_t *player);

/// Measurements a centered modal's list and footer depend on.
typedef struct mano_play_modal_layout_input {
    float viewport_height;
    float margin;
    float dialog_overhead;
    float fixed_body;
    float rows_height;
    float header_height;
    float footer_gap;
    float content_y;
    bool clamp_to_viewport;
} mano_play_modal_layout_input_t;

typedef struct mano_play_modal_list_layout {
    float height;
    float list_height;
    float list_y;
    float footer_top;
} mano_play_modal_list_layout_t;

mano_play_modal_list_layout_t
mano_play_modal_list_layout(mano_play_modal_layout_input_t input);

/// Resolves a stage image relative to the active game's asset cache.
bool mano_play_resolve_stage_image(mano_game_t *game, const char *path,
                                   size_t path_size,
                                   mano_play_stage_image_t *out);

/// Draws a stage background covering the viewport and keeping its ratio.
void mano_play_draw_stage_background(mano_frame_t *frame,
                                     mano_play_stage_image_t background);

/// Draws the conversation pane of the computer players window: replies on the
/// left, heard lines on the right, and tool and observed lines centered.
void mano_play_draw_conversation(mano_frame_t *frame,
                                 const mano_bot_info_t *bot,
                                 mano_bot_window_view_t *view, mano_rect_t pane,
                                 bool ready, float opacity,
                                 struct mano_play_room_driver *driver);

/// Draws the empty conversation pane shown when no computer player exists.
void mano_play_draw_conversation_empty(mano_frame_t *frame, mano_rect_t pane,
                                       float opacity);

#endif // MANO_GAME_UI_PLAY_SHARED_H
