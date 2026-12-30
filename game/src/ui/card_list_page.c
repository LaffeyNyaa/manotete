#include "manotete/game/ui/card_list_page.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/cards_dialog.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

#define LIST_GAP 16.0F
#define LIST_PADDING 16.0F
#define MODAL_SPEED 8.0F

struct mano_card_list_page {
    bool assets_ready;
    mano_text_list_t asset_paths;
    size_t asset_paths_revision;
    mano_fade_t assets_fade;
    mano_fade_t delete_modal;
    mano_fade_t import_modal;
    mano_fade_t overwrite_modal;
    mano_fade_t message_modal;
    size_t package_revision_seen;
    char import_text[MANO_GAME_MESSAGE_CAPACITY];
    char overwrite_text[MANO_GAME_MESSAGE_CAPACITY];
    char message_text[MANO_GAME_MESSAGE_CAPACITY];
};

static void init_fade(mano_fade_t *fade, float speed) {
    fade->current = 0.0F;
    fade->target = 0.0F;
    fade->speed = speed;
}

void mano_card_view_list_destroy(mano_card_view_list_t *list) {
    if (list == NULL) {
        return;
    }

    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

bool mano_card_view_list_push(mano_card_view_list_t *list,
                              const mano_card_view_t *view) {
    if (list->count == list->capacity) {
        const size_t capacity = list->capacity == 0 ? 8 : list->capacity * 2;

        mano_card_view_t *items =
            realloc(list->items, capacity * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = capacity;
    }

    list->items[list->count++] = *view;
    return true;
}

mano_card_list_page_t *mano_card_list_page_create(void) {
    mano_card_list_page_t *view = calloc(1, sizeof(*view));

    if (view == NULL) {
        return NULL;
    }

    mano_text_list_init(&view->asset_paths);
    init_fade(&view->assets_fade, 3.0F);
    init_fade(&view->delete_modal, MODAL_SPEED);
    init_fade(&view->import_modal, MODAL_SPEED);
    init_fade(&view->overwrite_modal, MODAL_SPEED);
    init_fade(&view->message_modal, MODAL_SPEED);
    return view;
}

void mano_card_list_page_destroy(mano_card_list_page_t *view) {
    if (view == NULL) {
        return;
    }

    mano_text_list_destroy(&view->asset_paths);
    free(view);
}

float mano_card_list_page_image_aspect(const mano_game_t *game,
                                       mano_texture_id_t texture) {
    if (texture == MANO_TEXTURE_NONE) {
        return 1.0F;
    }

    const mano_pixel_size_t size =
        mano_renderer_texture_size(mano_game_gpu((mano_game_t *)game), texture);

    if (size.width <= 0 || size.height <= 0) {
        return 1.0F;
    }

    return (float)size.width / (float)size.height;
}

void mano_card_list_page_enter_character_edit(mano_game_t *game, size_t index) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);
    mano_character_editor_state_destroy(editor);
    mano_character_editor_state_init(editor);
    editor->character_index = index;
    mano_game_set_screen(game, MANO_SCREEN_CHARACTER_EDIT);
}

void mano_card_list_page_enter_map_edit(mano_game_t *game, size_t index) {
    mano_map_editor_state_t *editor = mano_game_map_editor(game);
    // Move the floor memory out before destroy so the retained map entries stay
    // owned instead of being freed and then restored as dangling pointers.
    const mano_map_floor_memory_t remembered = editor->floor_memory;
    editor->floor_memory = (mano_map_floor_memory_t){0};

    mano_map_editor_state_destroy(editor);
    mano_map_editor_state_init(editor);
    editor->floor_memory = remembered;
    editor->map_index = index;
    mano_game_set_screen(game, MANO_SCREEN_MAP_EDIT);
}

void mano_card_list_page_collect_character_cards(mano_game_t *game,
                                                 mano_card_view_list_t *cards) {
    const mano_character_list_t *characters =
        mano_store_characters((mano_store_t *)mano_game_data(game));

    if (characters == NULL) {
        return;
    }

    for (size_t index = 0; index < characters->count; ++index) {
        const mano_character_t *entry = &characters->items[index];
        mano_card_view_t card;
        memset(&card, 0, sizeof(card));
        card.name = entry->name;
        card.name_size = entry->name != NULL ? strlen(entry->name) : 0;
        card.fit = MANO_CARD_FIT_CONTAIN;
        card.name_tint = mano_theme_body_text;
        card.deletable = true;

        if (entry->expressions.count > 0) {
            const char *sprite = entry->expressions.items[0].sprite;

            card.image = sprite != NULL
                             ? mano_game_resolve_texture(game, sprite)
                             : MANO_TEXTURE_NONE;

            card.image_aspect =
                mano_card_list_page_image_aspect(game, card.image);
        }

        if (!mano_card_view_list_push(cards, &card)) {
            return;
        }
    }
}

void mano_card_list_page_collect_map_cards(mano_game_t *game,
                                           mano_card_view_list_t *cards) {
    const mano_map_list_t *maps =
        mano_store_maps((mano_store_t *)mano_game_data(game));

    if (maps == NULL) {
        return;
    }

    for (size_t index = 0; index < maps->count; ++index) {
        const mano_map_t *entry = &maps->items[index];
        mano_card_view_t card;
        memset(&card, 0, sizeof(card));
        card.name = entry->name;
        card.name_size = entry->name != NULL ? strlen(entry->name) : 0;
        card.fit = MANO_CARD_FIT_COVER;
        card.name_tint = mano_theme_body_text;

        card.image = entry->thumbnail != NULL
                         ? mano_game_resolve_texture(game, entry->thumbnail)
                         : MANO_TEXTURE_NONE;

        card.image_aspect = mano_card_list_page_image_aspect(game, card.image);
        card.deletable = true;

        if (!mano_card_view_list_push(cards, &card)) {
            return;
        }
    }
}

size_t mano_card_list_page_create_character_card(mano_game_t *game) {
    size_t index = 0;
    mano_store_character_create((mano_store_t *)mano_game_data(game), &index);
    return index;
}

size_t mano_card_list_page_create_map_card(mano_game_t *game) {
    size_t index = 0;
    mano_store_map_create((mano_store_t *)mano_game_data(game), &index);
    return index;
}

void mano_card_list_page_draw_loading(mano_frame_t *frame,
                                      const mano_page_boxes_t *boxes) {
    const char *label =
        mano_locale_tr(mano_locale_instance(), "loadingTitle", 12);

    const size_t label_size = label != NULL ? strlen(label) : 0;

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_secondary,
                             MANO_TEXT_ALIGN_CENTER, 0.0F, MANO_FONT_FACE_BODY);

    const float height = mano_text_engine_line_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), &style);

    const mano_rect_t box = {boxes->content.x + 24.0F, boxes->content.y + 24.0F,
                             boxes->content.w - 48.0F, height};

    mano_screen_label(frame, box, label, label_size, MANO_THEME_BODY_SIZE,
                      mano_theme_secondary, MANO_TEXT_ALIGN_CENTER);
}

bool mano_card_list_page_update_modal_fades(mano_game_t *game,
                                            mano_frame_t *frame,
                                            mano_card_list_page_t *view) {
    const mano_package_modal_t active =
        mano_package_flow_active_modal(mano_game_packages(game));

    mano_fade_sync(&view->delete_modal, *mano_game_delete_confirm_open(game));
    mano_fade_sync(&view->import_modal, active == MANO_PACKAGE_MODAL_IMPORT);

    mano_fade_sync(&view->overwrite_modal,
                   active == MANO_PACKAGE_MODAL_OVERWRITE);

    mano_fade_sync(&view->message_modal, active == MANO_PACKAGE_MODAL_MESSAGE);

    mano_screen_advance_fade(frame, &view->delete_modal);
    mano_screen_advance_fade(frame, &view->import_modal);
    mano_screen_advance_fade(frame, &view->overwrite_modal);
    mano_screen_advance_fade(frame, &view->message_modal);

    return active != MANO_PACKAGE_MODAL_NONE ||
           mano_fade_visible(&view->delete_modal) ||
           mano_fade_visible(&view->import_modal) ||
           mano_fade_visible(&view->overwrite_modal) ||
           mano_fade_visible(&view->message_modal);
}

void mano_card_list_page_update_delete_modal(mano_game_t *game,
                                             mano_frame_t *frame,
                                             mano_card_list_page_t *view) {
    if (!mano_fade_visible(&view->delete_modal)) {
        return;
    }

    char text[MANO_GAME_MESSAGE_CAPACITY];

    const bool known =
        mano_cards_dialog_delete_confirm_text(game, text, sizeof(text));

    const mano_card_dialog_action_t action = mano_cards_draw_delete_modal(
        frame, mano_fade_alpha(&view->delete_modal),
        mano_fade_revealed(&view->delete_modal), text,
        known ? strlen(text) : 0);

    if (action == MANO_CARD_DIALOG_ACTION_CONFIRM) {
        mano_game_execute_delete(game);
        *mano_game_delete_confirm_open(game) = false;
    } else if (action == MANO_CARD_DIALOG_ACTION_CANCEL) {
        *mano_game_delete_confirm_open(game) = false;
    }
}

void mano_card_list_page_update_package_modals(mano_game_t *game,
                                               mano_frame_t *frame,
                                               mano_card_list_page_t *view) {
    const mano_package_modal_t active =
        mano_package_flow_active_modal(mano_game_packages(game));

    char **message = mano_package_flow_message(mano_game_packages(game));

    char **overwrite =
        mano_package_flow_overwrite_text(mano_game_packages(game));

    if (active == MANO_PACKAGE_MODAL_IMPORT && message != NULL &&
        *message != NULL) {
        mano_screen_store_text(view->import_text, sizeof(view->import_text),
                               *message, strlen(*message));
    } else if (active == MANO_PACKAGE_MODAL_OVERWRITE && overwrite != NULL &&
               *overwrite != NULL) {
        mano_screen_store_text(view->overwrite_text,
                               sizeof(view->overwrite_text), *overwrite,
                               strlen(*overwrite));
    } else if (active == MANO_PACKAGE_MODAL_MESSAGE && message != NULL &&
               *message != NULL) {
        mano_screen_store_text(view->message_text, sizeof(view->message_text),
                               *message, strlen(*message));
    }

    if (mano_fade_visible(&view->import_modal)) {
        const char *title =
            mano_locale_tr(mano_locale_instance(), "dialogImportTitle", 17);

        const char *confirm =
            mano_locale_tr(mano_locale_instance(), "commonOk", 8);

        const mano_card_dialog_action_t action = mano_cards_draw_package_modal(
            frame, mano_fade_alpha(&view->import_modal),
            mano_fade_revealed(&view->import_modal), title,
            title != NULL ? strlen(title) : 0, view->import_text,
            strlen(view->import_text), confirm,
            confirm != NULL ? strlen(confirm) : 0, false, false);

        if (action != MANO_CARD_DIALOG_ACTION_NONE) {
            mano_package_flow_close_modal(mano_game_packages(game));
        }
    }

    if (mano_fade_visible(&view->overwrite_modal)) {
        const char *title =
            mano_locale_tr(mano_locale_instance(), "dialogOverwriteTitle", 20);

        const char *confirm =
            mano_locale_tr(mano_locale_instance(), "commonImport", 12);

        const mano_card_dialog_action_t action = mano_cards_draw_package_modal(
            frame, mano_fade_alpha(&view->overwrite_modal),
            mano_fade_revealed(&view->overwrite_modal), title,
            title != NULL ? strlen(title) : 0, view->overwrite_text,
            strlen(view->overwrite_text), confirm,
            confirm != NULL ? strlen(confirm) : 0, true, false);

        if (action == MANO_CARD_DIALOG_ACTION_CONFIRM) {
            mano_package_flow_confirm_overwrite(mano_game_packages(game));
        } else if (action == MANO_CARD_DIALOG_ACTION_CANCEL) {
            mano_package_flow_close_modal(mano_game_packages(game));
        }
    }

    if (mano_fade_visible(&view->message_modal)) {
        const char *title =
            mano_locale_tr(mano_locale_instance(), "dialogImportTitle", 17);

        const mano_card_dialog_action_t action = mano_cards_draw_message_modal(
            frame, mano_fade_alpha(&view->message_modal),
            mano_fade_revealed(&view->message_modal), title,
            title != NULL ? strlen(title) : 0, view->message_text,
            strlen(view->message_text));

        if (action != MANO_CARD_DIALOG_ACTION_NONE) {
            mano_package_flow_close_modal(mano_game_packages(game));
        }
    }

    if (mano_fade_released(&view->import_modal)) {
        view->import_text[0] = '\0';
    }

    if (mano_fade_released(&view->overwrite_modal)) {
        view->overwrite_text[0] = '\0';
    }

    if (mano_fade_released(&view->message_modal)) {
        view->message_text[0] = '\0';
    }
}

void mano_card_list_page_draw_chrome(mano_game_t *game, mano_frame_t *frame,
                                     const mano_page_boxes_t *boxes,
                                     const mano_card_list_spec_t *spec) {
    const char *title = mano_locale_tr(mano_locale_instance(), spec->title_key,
                                       spec->title_key_size);

    if (mano_screen_page_header(frame, title, title != NULL ? strlen(title) : 0,
                                true, 1.0F)) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    const char *import_label =
        mano_locale_tr(mano_locale_instance(), "commonImport", 12);

    if (mano_screen_draw_header_action(
            frame, spec->import_id, import_label,
            import_label != NULL ? strlen(import_label) : 0)) {
        mano_dialog_host_open_dialog(mano_game_dialogs(game), spec->import_kind,
                                     spec->import_filter_key,
                                     spec->import_filter_key_size, NULL, 0);
    }

    mano_screen_page_panel(frame, boxes->panel);
}

void mano_card_list_page_draw_grid(mano_game_t *game, mano_frame_t *frame,
                                   const mano_page_boxes_t *boxes,
                                   const mano_card_list_spec_t *spec,
                                   const mano_card_view_list_t *cards,
                                   float reveal) {
    const mano_card_grid_layout_t probe = mano_cards_measure_grid(
        (mano_rect_t){0.0F, 0.0F, boxes->content.w, 0.0F}, cards->count, true,
        &spec->style);

    const float grid_width =
        (probe.height > boxes->scroll.h ? boxes->scroll.w - 10.0F
                                        : boxes->scroll.w) -
        (LIST_PADDING * 2.0F);

    const mano_card_grid_layout_t layout =
        grid_width < boxes->content.w
            ? mano_cards_measure_grid(
                  (mano_rect_t){0.0F, 0.0F, grid_width, 0.0F}, cards->count,
                  true, &spec->style)
            : probe;

    const float offset =
        mano_scroll_widget_area(mano_frame_scrolling(frame), spec->scroll_id,
                                boxes->scroll, layout.height);

    const mano_rect_t grid_area = {boxes->content.x, boxes->content.y - offset,
                                   grid_width, layout.height};

    const char *plus_label = mano_locale_tr(
        mano_locale_instance(), spec->plus_key, spec->plus_key_size);

    const mano_card_grid_result_t result =
        mano_cards_draw_grid(frame, spec->card_family, spec->card_family_size,
                             grid_area, cards->items, cards->count, plus_label,
                             plus_label != NULL ? strlen(plus_label) : 0,
                             &spec->style, NULL, reveal);

    if (result.has_deleted) {
        *mano_game_delete_confirm_open(game) = true;
        *mano_game_delete_type(game) = spec->delete_kind;
        *mano_game_delete_index(game) = result.deleted;
    }

    if (result.has_pressed && spec->open_edit != NULL) {
        spec->open_edit(game, result.pressed);
    }

    if (result.plus_pressed && spec->create != NULL) {
        spec->open_edit(game, spec->create(game));
    }

    const mano_scroll_view_t view = {layout.height, offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), spec->scroll_id,
                                boxes->scroll, view, 1.0F);
}

void mano_card_list_page_draw(mano_game_t *game, mano_card_list_page_t *view,
                              const mano_card_list_spec_t *spec) {
    if (view == NULL || spec == NULL) {
        return;
    }

    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    const mano_page_boxes_t boxes = mano_screen_page_panel_boxes(
        frame, (mano_page_insets_t){LIST_GAP, LIST_PADDING});

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
        mano_theme_backdrop);

    // Re-requesting the textures every frame costs an absolute path per card;
    // the cached path list stays until a package import changes the data.
    const bool ready = view->assets_ready ||
                       mano_screen_host_screen_assets_ready_cached(
                           mano_game_screens_ui(game), spec->screen,
                           &view->asset_paths, &view->asset_paths_revision);

    view->assets_ready = ready;

    mano_fade_sync(&view->assets_fade, ready);
    mano_screen_advance_fade(frame, &view->assets_fade);
    const float reveal = mano_fade_alpha(&view->assets_fade);

    const bool blocked =
        mano_card_list_page_update_modal_fades(game, frame, view);

    if (blocked) {
        mano_focus_state_set_interactive(mano_frame_focus(frame), false);
    }

    mano_card_view_list_t cards;
    memset(&cards, 0, sizeof(cards));

    if (ready && spec->collect != NULL) {
        spec->collect(game, &cards);
    }

    mano_card_list_page_draw_chrome(game, frame, &boxes, spec);

    if (!ready) {
        mano_card_list_page_draw_loading(frame, &boxes);
    } else {
        mano_card_list_page_draw_grid(game, frame, &boxes, spec, &cards,
                                      reveal);
    }

    mano_focus_state_set_interactive(mano_frame_focus(frame), true);
    mano_card_list_page_update_delete_modal(game, frame, view);
    mano_card_list_page_update_package_modals(game, frame, view);

    const size_t revision =
        mano_package_flow_revision(mano_game_packages(game));

    if (view->package_revision_seen != revision) {
        view->package_revision_seen = revision;
        view->assets_ready = false;
    }

    mano_card_view_list_destroy(&cards);
}
