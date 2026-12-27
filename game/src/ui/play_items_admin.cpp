#include "manotete/game/ui/play_items_admin.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/item/item_labels.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

/// One row's columns, bundled so the rectangle and its two action widgets can
/// never trade places at the call site.
struct items_row_boxes {
    engine::ui::rect thumb;
    engine::ui::rect name;
    engine::ui::rect location;
    engine::ui::rect edit;
    engine::ui::rect cross;
};

/// The widths a row reserves for its location column and its Edit button.
struct items_row_widths {
    float location;
    float edit;
};

/// The fade opacity and the measured Add width the header row draws with.
struct items_header_paint {
    float opacity;
    float add_width;
};

/// The measured Edit width and the fade opacity a row draws with.
struct items_row_paint {
    float edit_width;
    float opacity;
};

/// The action a row reports back to the list.
enum class items_row_action : std::uint8_t { None, Edit, Remove };

constexpr float items_window_width = 880.0F;
constexpr float items_window_height = 560.0F;
constexpr float items_row_height = 72.0F;
constexpr float items_row_gap = 8.0F;
constexpr float items_row_padding = 12.0F;
constexpr float items_thumb_size = 56.0F;
constexpr float items_column_gap = 12.0F;
constexpr float items_header_gap = 12.0F;
constexpr float items_footer_gap = 16.0F;
constexpr float items_action_height = 32.0F;
constexpr float items_cross_size = 32.0F;
constexpr int items_action_font = 16;
constexpr int items_location_font = 16;
constexpr float items_location_share = 0.40F;

/// The scene's display name, empty when the item points outside the map.
/// @param room Read-only room state consulted for this frame.
/// @param index Zero-based index into the surrounding list.
/// @return Borrowed text, valid while `room` is.
std::string_view scene_label(const play::room &room, std::int32_t index) {
    if (index < 0 ||
        static_cast<std::size_t>(index) >= room.map.scenes.size()) {
        return {};
    }

    return room.map.scenes.at(static_cast<std::size_t>(index)).name;
}

/// The localized location of an item, resolving a scene index to its name.
/// @param where Location to render.
/// @param room Read-only room state consulted for this frame.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when formatting allocates.
std::string location_label(const item::location &where,
                           const play::room &room) {
    return item::location_text(where, scene_label(room, where.scene));
}

/// The texture of one item's image, or `texture_none` until it is local.
/// @param game Game services supplying state, settings and engine handles.
/// @param driver Room driver submitting actions on the caller's behalf.
/// @param entry Item whose image is resolved.
/// @return The uploaded texture, or `texture_none` while unavailable.
/// @throws std::bad_alloc when loading the path allocates.
engine::gpu::texture_id item_texture(core::game &game,
                                     play::room_driver &driver,
                                     const item::definition &entry) {
    if (!entry.has_image) {
        return engine::gpu::texture_none;
    }

    const std::string path = driver.item_image_path(entry.image_hash);

    return path.empty() ? engine::gpu::texture_none
                        : game.assets()->texture(path);
}

items_row_boxes items_row_layout(const rect &row,
                                 const items_row_widths &widths) {
    const float left = row.x + items_row_padding;

    const rect thumb{
        .x = left,
        .y = row.y + ((row.h - items_thumb_size) * 0.5F),
        .w = items_thumb_size,
        .h = items_thumb_size,
    };

    const float action_y = row.y + ((row.h - items_action_height) * 0.5F);

    const rect cross{
        .x = row.right() - items_row_padding - items_cross_size,
        .y = row.y + ((row.h - items_cross_size) * 0.5F),
        .w = items_cross_size,
        .h = items_cross_size,
    };

    const rect edit{
        .x = cross.x - items_column_gap - widths.edit,
        .y = action_y,
        .w = widths.edit,
        .h = items_action_height,
    };

    const float text_left = thumb.right() + (items_column_gap * 2.0F);
    const float text_right = edit.x - items_column_gap;

    const rect location{
        .x = text_right - widths.location,
        .y = row.y,
        .w = widths.location,
        .h = row.h,
    };

    const rect name{
        .x = text_left,
        .y = row.y,
        .w = std::max(1.0F, location.x - items_column_gap - text_left),
        .h = row.h,
    };

    return {
        .thumb = thumb,
        .name = name,
        .location = location,
        .edit = edit,
        .cross = cross,
    };
}

/// Draws the item list's header: the newest outcome on the left and the Add
/// button at the top right.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Item window state the call reads and updates.
/// @param header Box the header row occupies.
/// @param ready True when the action is enabled and acknowledged.
/// @param paint Fade opacity and measured Add width for this frame.
/// @return True when the Add button was pressed this frame.
/// @throws std::bad_alloc when drawing or measuring allocates.
bool draw_items_header(frame &frame, items_admin_state &state,
                       const rect &header, bool ready,
                       const items_header_paint &paint) {
    const rect add_box{
        .x = header.right() - paint.add_width,
        .y = header.y,
        .w = paint.add_width,
        .h = header.h,
    };

    button_style add_style;
    add_style.alpha = paint.opacity;
    add_style.disabled = !ready;

    const bool add_pressed =
        frame.buttons().button(widget_key("play-items-add"), add_box,
                               engine::i18n::tr(key::commonAdd), add_style);

    const rect feedback_box{
        .x = header.x,
        .y = header.y,
        .w = std::max(1.0F, add_box.x - items_column_gap - header.x),
        .h = header.h,
    };

    screen_helpers::label_elided(frame, feedback_box, state.feedback,
                                 theme::small_size,
                                 theme::secondary.scaled_alpha(paint.opacity));

    return ready && add_pressed;
}

/// Draws one item row and reports the action the player took on it.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param driver Room driver submitting actions on the caller's behalf.
/// @param room Room state providing scenes for the location labels.
/// @param entry Item the row renders.
/// @param index Zero-based index of the row in the list.
/// @param box Row rectangle in logical pixels.
/// @param ready True when the row may react to a press.
/// @param paint Measured Edit width and fade opacity for this frame.
/// @return The action the player took, if any.
/// @throws std::bad_alloc when drawing or measuring allocates.
items_row_action draw_items_row(core::game &game, frame &frame,
                                play::room_driver &driver,
                                const play::room &room,
                                const item::definition &entry,
                                std::size_t index, const rect &box, bool ready,
                                const items_row_paint &paint) {
    const float location_width = std::max(1.0F, box.w * items_location_share);
    const float opacity = paint.opacity;

    const items_row_boxes boxes = items_row_layout(
        box, {.location = location_width, .edit = paint.edit_width});

    const widget_id row_id = widget_key("play-items-row", index);

    play_shared_helpers::draw_row_face(frame, row_id, box, false, false,
                                       opacity);

    const card_geometry thumb_card =
        card_geometry_flush(boxes.thumb, theme::control_radius);

    card_surface_helpers::draw_card_face(
        frame, thumb_card,
        {
            .tint = theme::control,
            .border = theme::border,
            .image = item_texture(game, driver, entry),
            .image_aspect = 0.0F,
            .fit = card_fit::Contain,
            .opacity = opacity,
        });

    text_style name_style = engine::ui::make_text_style(
        theme::body_size, theme::body_text.scaled_alpha(opacity),
        text_align::Left, boxes.name.h);

    name_style.ellipsis = true;

    frame.surfaces().text().draw(frame.surfaces().draw(), entry.name,
                                 boxes.name, name_style);

    text_style location_style = engine::ui::make_text_style(
        items_location_font, theme::secondary.scaled_alpha(opacity),
        text_align::Left, boxes.location.h);

    location_style.ellipsis = true;

    frame.surfaces().text().draw(frame.surfaces().draw(),
                                 location_label(entry.where, room),
                                 boxes.location, location_style);

    button_style edit_style;
    edit_style.alpha = opacity;
    edit_style.disabled = !ready;
    edit_style.font_size = items_action_font;

    const bool edit_pressed =
        frame.buttons().button(widget_key("play-items-edit", index), boxes.edit,
                               engine::i18n::tr(key::commonEdit), edit_style);

    const widget_id cross_id = widget_key("play-items-remove", index);

    const card_geometry cross_card =
        card_geometry_flush(boxes.cross, theme::control_radius);

    const rect cross_slot = card_cross_slot(cross_card);

    const bool over_cross = ready && frame.hot(cross_slot);

    if (over_cross && frame.pointer().buttons().pressed &&
        frame.focus().pressed_id() == 0) {
        frame.focus().set_pressed_id(cross_id);
    }

    bool remove_pressed = false;

    if (frame.pointer().buttons().released &&
        frame.focus().pressed_id() == cross_id) {
        frame.focus().set_pressed_id(0);
        remove_pressed = over_cross;
    }

    card_surface_helpers::draw_card_cross(
        frame, cross_id, frame.state(cross_id), cross_card, ready, opacity);

    if (remove_pressed) {
        return items_row_action::Remove;
    }

    return ready && edit_pressed ? items_row_action::Edit
                                 : items_row_action::None;
}
} // namespace

std::string_view items_admin_helpers::image_file_name(std::string_view rel) {
    const std::size_t slash = rel.find_last_of("/\\");
    return slash == std::string_view::npos ? rel : rel.substr(slash + 1);
}

void items_admin_helpers::open_remove(items_admin_state &state,
                                      const item::definition &entry) {
    state.remove_id = entry.id;
    state.remove_name = entry.name;
    state.remove_open = true;
}

void play_view::draw_items_window(core::game &game, frame &frame, bool open) {
    play_view &state = *this;
    items_admin_state &items = state.items_admin();

    const float opacity = items.items.alpha();

    if (opacity <= 0.0F) {
        return;
    }

    play::driver *active = game.active_play_driver();

    play::room_driver *driver =
        active != nullptr ? active->as_room_driver() : nullptr;

    const play::room *room = game.active_play_room();

    if (driver == nullptr || room == nullptr) {
        return;
    }

    const bool covered = items.editor.visible() || items.remove.visible();

    const bool ready = open && items.items.revealed() && !covered;

    const dialog_window shell{frame,
                              {
                                  .width = items_window_width,
                                  .height = items_window_height,
                                  .margin = play_modal_margin,
                              },
                              engine::i18n::tr(key::itemsAdminTitle),
                              opacity,
                              open && items.items.revealed()};

    const rect area = shell.content();
    const rect footer = shell.footer_box();

    const std::uint64_t generation = driver->item_feedback_generation();

    if (generation != 0 && generation != items.feedback_seen &&
        driver->item_result().action != item::admin_action::Action) {
        items.feedback_seen = generation;
        items.feedback = driver->item_feedback_text();
    }

    const float items_header_height = engine::ui::row_height;

    const rect header{
        .x = area.x,
        .y = area.y,
        .w = area.w,
        .h = items_header_height,
    };

    const float add_width =
        button_width(frame, engine::i18n::tr(key::commonAdd),
                     {.size = theme::body_size, .height = items_header_height});

    if (draw_items_header(frame, items, header, ready,
                          {.opacity = opacity, .add_width = add_width})) {
        items_admin_helpers::open_add(items, game);
    }

    const float body_top = header.bottom() + items_header_gap;

    const rect body{
        .x = area.x,
        .y = body_top,
        .w = area.w,
        .h = std::max(0.0F, footer.y - items_footer_gap - body_top),
    };

    const std::vector<item::definition> &entries = driver->items();

    const float stride = items_row_height + items_row_gap;
    const float content_height = stride * static_cast<float>(entries.size());

    const float row_width =
        engine::ui::scroll_content_width(body, content_height);

    const widget_id scroll_id = widget_key("play-items-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, body, content_height);

    const float edit_width = button_width(
        frame, engine::i18n::tr(key::commonEdit),
        {.size = items_action_font, .height = items_action_height});

    float y = body.y - offset;

    for (std::size_t index = 0; index < entries.size(); ++index) {
        const item::definition &entry = entries.at(index);

        const rect row{
            .x = body.x,
            .y = y,
            .w = row_width,
            .h = items_row_height,
        };

        const items_row_action action = draw_items_row(
            game, frame, *driver, *room, entry, index, row, ready,
            {.edit_width = edit_width, .opacity = opacity});

        if (action == items_row_action::Edit) {
            items_admin_helpers::open_edit(items, game, entry);
        } else if (action == items_row_action::Remove) {
            items_admin_helpers::open_remove(items, entry);
        }

        y += stride;
    }

    frame.scrolling().scroll_area_end(
        scroll_id, body, {.content_height = content_height, .offset = offset},
        opacity);

    if (entries.empty()) {
        screen_helpers::label(
            frame, body, engine::i18n::tr(key::itemsAdminEmpty),
            theme::small_size, theme::secondary.scaled_alpha(opacity),
            text_align::Center);
    }

    const std::string_view close_label = engine::i18n::tr(key::commonClose);

    const rect close_box = button_box(
        frame, {.x = footer.x, .y = footer.y}, close_label,
        {.size = theme::body_size, .height = theme::modal_footer_height});

    button_style close_style;
    close_style.alpha = opacity;

    if (frame.buttons().button(widget_key("play-items-close"), close_box,
                               close_label, close_style) &&
        ready) {
        items.items_open = false;
    }

    if (ready && !items.editor_open && !items.remove_open &&
        screen_helpers::consume_escape(frame)) {
        items.items_open = false;
    }
}

void play_view::draw_items_remove(core::game &game, frame &frame, bool open) {
    play_view &state = *this;
    items_admin_state &items = state.items_admin();

    const float opacity = items.remove.alpha();

    if (opacity <= 0.0F) {
        return;
    }

    play::driver *active = game.active_play_driver();

    play::room_driver *driver =
        active != nullptr ? active->as_room_driver() : nullptr;

    if (driver == nullptr) {
        return;
    }

    const bool ready = open && items.remove.revealed();

    const dialog_window shell{frame,
                              {
                                  .width = 480.0F,
                                  .height = 208.0F,
                                  .margin = play_modal_margin,
                              },
                              engine::i18n::tr(key::itemsAdminDeleteTitle),
                              opacity,
                              ready};

    const rect area = shell.content();

    text_style question_style = engine::ui::make_text_style(
        theme::body_size, theme::body_text.scaled_alpha(opacity),
        text_align::Left, 0.0F);

    question_style.wrap = true;

    const std::string question =
        engine::i18n::format(key::itemsAdminDeleteConfirm, items.remove_name);

    const float question_height = frame.surfaces().text().measure_height(
        question, question_style, area.w);

    frame.surfaces().text().draw(
        frame.surfaces().draw(), question,
        {.x = area.x, .y = area.y, .w = area.w, .h = question_height},
        question_style);

    const rect footer{
        .x = area.x,
        .y = area.y + area.h - theme::modal_footer_height,
        .w = area.w,
        .h = theme::modal_footer_height,
    };

    const dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = engine::i18n::tr(key::commonDelete),
            .cancel = engine::i18n::tr(key::commonCancel),
        },
        {
            .confirm_primary = false,
            .confirm_danger = true,
            .confirm_enabled = items.remove_id != 0,
            .opacity = opacity,
        },
        widget_key("play-items-delete-confirm"),
        widget_key("play-items-delete-cancel"));

    const bool cancelled =
        form_helpers::dialog_cancelled(frame, action == dialog_action::Cancel);

    if (cancelled) {
        items.remove_open = false;
    } else if (action == dialog_action::Confirm && ready &&
               items.remove_id != 0) {
        driver->submit_item_delete(items.remove_id);
        items.remove_open = false;
    }
}
} // namespace manotete::game::ui
