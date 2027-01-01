#include "manotete/game/ui/map_music.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/map_edit_page.h"
#include "manotete/game/ui/map_music_modal.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

void mano_map_music_draw_modal(const mano_game_t *game,
                               const mano_frame_t *frame,
                               const mano_map_state_t *view) {
    mano_map_t *map_data = mano_game_current_map(game);

    if (map_data == NULL) {
        return;
    }

    mano_map_music_sync_preview(game);

    mano_map_music_modal_layout_t layout =
        mano_map_music_measure_modal(map_data->musics.count);

    const float opacity = mano_modal_alpha(view->music_modal.current);

    const bool ready =
        mano_game_map_editor(game)->music_modal_open && opacity >= 1.0F;

    const char *title = TR("mapMusic");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){.width = MANO_MAP_MUSIC_PANEL_WIDTH,
                              .height = layout.shell_height,
                              .margin = MANO_MAP_MUSIC_MODAL_MARGIN},
        title, strlen(title), opacity, ready);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t content = mano_dialog_window_content(shell);
    layout.list_height = fmaxf(0.0F, content.h - layout.chrome);

    layout.list_box = (mano_rect_t){
        .x = content.x,
        .y = content.y + MANO_MAP_MUSIC_LIST_TOP,
        .w = content.w,
        .h = layout.list_height,
    };

    layout.rows_width =
        mano_scroll_content_width(layout.list_box, layout.rows_height);

    const char *add = TR("musicAdd");

    const float add_width = mano_screen_button_width(
        frame, add, strlen(add),
        (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                .padding = 12.0F,
                                .height = MANO_MAP_MUSIC_BAR_HEADER_HEIGHT});

    layout.add_box = (mano_rect_t){
        .x = mano_rect_right(content) - add_width,
        .y = content.y + MANO_MAP_MUSIC_HEADER_TOP,
        .w = add_width,
        .h = MANO_MAP_MUSIC_BAR_HEADER_HEIGHT,
    };

    const mano_button_style_t add_style = {.alpha = opacity};

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("music-add", sizeof("music-add") - 1U),
            layout.add_box, add, strlen(add), &add_style)) {
        mano_dialog_host_open_dialog(mano_game_dialogs(game),
                                     MANO_DIALOG_KIND_MAP_MUSIC, "filterAudio",
                                     11U, "mp3;ogg", 7U);
    }

    mano_map_music_draw_header_and_rows(frame, game, map_data, content, &layout,
                                        opacity);

    const char *close = TR("musicClose");

    const float close_width = mano_screen_button_width(
        frame, close, strlen(close),
        (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                .padding = 12.0F,
                                .height = MANO_THEME_MODAL_FOOTER_HEIGHT});

    const mano_rect_t close_box = {
        .x = mano_rect_right(content) - close_width,
        .y = mano_rect_bottom(content) - MANO_THEME_MODAL_FOOTER_HEIGHT,
        .w = close_width,
        .h = MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const mano_button_style_t close_style = {.alpha = opacity};

    if (mano_button_widget_button(mano_frame_buttons(frame),
                                  mano_widget_key("music-close", 11), close_box,
                                  close, strlen(close), &close_style)) {
        mano_game_map_editor(game)->music_modal_open = false;
        mano_map_music_stop_preview(game);
    }

    mano_dialog_window_destroy(shell);
}
