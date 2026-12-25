#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/item/item_labels.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_items_admin.h"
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

constexpr float editor_window_width = 560.0F;
constexpr float editor_window_height = 620.0F;
constexpr float editor_label_share = 0.22F;
constexpr float editor_description_height = 132.0F;
constexpr float editor_label_gap = 8.0F;
constexpr float editor_note_gap = 12.0F;
constexpr float editor_row_gap = row_gap;
constexpr float editor_control_gap = 8.0F;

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

/// The selected location, or nullopt while the option list has no pick.
/// @param state Read-only state consulted for this frame.
/// @return The chosen location, or nullopt when none is selected.
std::optional<item::location>
selected_location(const items_admin_state &state) {
    if (!state.location_selected.has_value() ||
        *state.location_selected >= state.location_values.size()) {
        return std::nullopt;
    }

    return state.location_values.at(*state.location_selected);
}

/// Marks the newest prepared image of the room as already seen, so opening the
/// editor never folds an earlier upload into the draft.
/// @param state Item window state the call reads and updates.
/// @param game Game services supplying state, settings and engine handles.
void snapshot_image_sequence(items_admin_state &state, core::game &game) {
    play::driver *active = game.active_play_driver();

    play::room_driver *driver =
        active != nullptr ? active->as_room_driver() : nullptr;

    if (driver != nullptr) {
        state.image_sequence = driver->item_image_result().sequence;
    }
}

/// True when an option row names the same holder as the item's stored location.
/// A stored player location carries the persistent UUID the server assigned,
/// while the option built from the roster cannot know it, so a player row is
/// compared by nickname and character name instead.
/// @param option Location the dropdown offers.
/// @param stored Location the item already has.
/// @return True when both name the same place or holder.
bool location_names_option(const item::location &option,
                           const item::location &stored) {
    if (option.kind != stored.kind) {
        return false;
    }

    switch (option.kind) {
    case item::location_kind::Scene:
        return option.scene == stored.scene;

    case item::location_kind::UniqueRole:
        return option.character_id == stored.character_id &&
               option.character_name == stored.character_name;

    case item::location_kind::Player:
        return option.nickname == stored.nickname &&
               option.character_name == stored.character_name;
    }

    return false;
}

/// Rebuilds the location options from the room and selects the item's own
/// location, keeping an offline one as an extra row.
/// @param state Item window state the call reads and updates.
/// @param game Game services supplying state, settings and engine handles.
/// @param existing The item being edited, or nullptr when adding one.
/// @throws std::bad_alloc when an option string or vector grows.
void build_location_options(items_admin_state &state, core::game &game,
                            const item::definition *existing) {
    state.location_labels.clear();
    state.location_values.clear();

    const play::room *room = game.active_play_room();

    if (room != nullptr) {
        for (std::size_t index = 0; index < room->map.scenes.size(); ++index) {
            const item::location where =
                item::location::at_scene(static_cast<std::int32_t>(index));

            state.location_labels.push_back(
                item::location_text(where, room->map.scenes.at(index).name));

            state.location_values.push_back(where);
        }
    }

    for (const net::playable_role &role : game.playable_roles()) {
        if (!role.unique) {
            continue;
        }

        const item::location where = item::location::at_role(
            {.character_id = role.id, .name = role.name});

        state.location_labels.push_back(
            engine::i18n::format(key::itemsAdminUniqueOption, role.name));

        state.location_values.push_back(where);
    }

    if (room != nullptr) {
        for (const play::player &player : room->players) {
            if (!play_listed_player(player) || player.info.observer != 0) {
                continue;
            }

            const std::string_view nickname =
                net::wire_text(player.info.nickname);

            const std::string_view character =
                net::wire_text(player.info.character_name);

            const item::location where = item::location::at_player({
                .uuid = {},
                .nickname = nickname,
                .character_name = character,
            });

            state.location_labels.push_back(item::location_text(where, {}));
            state.location_values.push_back(where);
        }
    }

    std::optional<std::size_t> selected;

    if (existing != nullptr) {
        for (std::size_t index = 0; index < state.location_values.size();
             ++index) {
            if (location_names_option(state.location_values.at(index),
                                      existing->where)) {
                selected = index;
                break;
            }
        }

        if (!selected.has_value()) {
            selected = state.location_values.size();

            state.location_labels.push_back(engine::i18n::format(
                key::itemsAdminOffline,
                item::location_text(
                    existing->where,
                    room != nullptr ? scene_label(*room, existing->where.scene)
                                    : std::string_view{})));

            state.location_values.push_back(existing->where);
        }
    } else if (!state.location_values.empty()) {
        selected = std::size_t{0};
    }

    state.location_open = false;
    state.location_selected = selected;
}

/// Draws the image row: the read-only catalog file name and the Browse button.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Item window state the call reads and updates.
/// @param row The row's label and control boxes.
/// @param ready True when the action is enabled and acknowledged.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing or measuring allocates.
void draw_image_row(core::game &game, frame &frame, items_admin_state &state,
                    play::room_driver &driver, const row_boxes &row, bool ready,
                    float opacity) {
    screen_helpers::field_label(
        frame, row.label, engine::i18n::tr(key::itemsAdminImage), opacity);

    const float browse_width = button_width(
        frame, engine::i18n::tr(key::itemsAdminBrowse),
        {.size = theme::small_size, .height = engine::ui::row_height});

    const rect browse{
        .x = row.control.right() - browse_width,
        .y = row.control.y,
        .w = browse_width,
        .h = engine::ui::row_height,
    };

    const rect name_box{
        .x = row.control.x,
        .y = row.control.y,
        .w = std::max(1.0F, browse.x - editor_control_gap - row.control.x),
        .h = engine::ui::row_height,
    };

    const std::string_view shown =
        state.image_name.empty() ? engine::i18n::tr(key::itemsAdminNoImage)
                                 : std::string_view(state.image_name);

    screen_helpers::label_elided(
        frame, name_box, shown, theme::small_size,
        (state.image_name.empty() ? theme::secondary : theme::body_text)
            .scaled_alpha(opacity));

    button_style browse_style;
    browse_style.alpha = opacity;
    browse_style.disabled = !ready;
    browse_style.font_size = theme::small_size;

    if (frame.buttons().button(widget_key("play-items-browse"), browse,
                               engine::i18n::tr(key::itemsAdminBrowse),
                               browse_style) &&
        ready) {
        state.editor_error.clear();
        state.image_sequence = driver.item_image_result().sequence;

        game.open_dialog(core::dialog_kind::ItemImage, key::filterImages,
                         "jpg;jpeg;png;webp");
    }
}

/// Polls the newest prepared image and folds it into the draft, reporting a
/// failure on the editor's message line.
/// @param state Item window state the call reads and updates.
/// @param driver Room driver submitting actions on the caller's behalf.
/// @throws std::bad_alloc when storing the file name allocates.
void poll_image_result(items_admin_state &state, play::room_driver &driver) {
    const item::image_upload upload = driver.item_image_result();

    if (upload.sequence == 0 || upload.sequence <= state.image_sequence) {
        return;
    }

    state.image_sequence = upload.sequence;

    if (!upload.ok) {
        state.editor_error = engine::i18n::tr(key::itemErrorInvalidImage);
        return;
    }

    state.draft.has_image = true;
    state.draft.image_hash = upload.hash;
    state.draft.image_size = upload.size;

    state.image_name =
        std::string(items_admin_helpers::image_file_name(upload.rel));
}

/// Polls the newest admin item outcome of the save this editor submitted.
/// @param state Item window state the call reads and updates.
/// @param driver Room driver submitting actions on the caller's behalf.
/// @throws std::bad_alloc when storing the mapped reason allocates.
void poll_save_result(items_admin_state &state, play::room_driver &driver) {
    if (!state.submitted) {
        return;
    }

    const item::admin_result result = driver.item_result();

    if (result.sequence == 0 || result.sequence <= state.result_sequence) {
        return;
    }

    state.result_sequence = result.sequence;

    if (result.action == item::admin_action::Action) {
        return;
    }

    state.submitted = false;

    if (result.ok) {
        state.feedback = engine::i18n::tr(key::itemResultOk);
        state.feedback_seen = driver.item_feedback_generation();
        state.editor_open = false;
        return;
    }

    state.editor_error =
        result.reason_key.empty()
            ? std::string(engine::i18n::tr(key::itemErrorInvalidName))
            : std::string(engine::i18n::tr(result.reason_key));
}

/// The state line the editor shows under its fields: the save in flight, the
/// image upload in flight, or nothing.
/// @param state Read-only state consulted for this frame.
/// @param uploading True while the room still prepares the picked image.
/// @return Borrowed localized text, empty when nothing is pending.
std::string_view pending_label(const items_admin_state &state, bool uploading) {
    if (state.submitted) {
        return engine::i18n::tr(key::itemsAdminSaving);
    }

    if (uploading) {
        return engine::i18n::tr(key::itemsAdminUploading);
    }

    return {};
}

/// The height one message line takes at the row width, zero when it is empty.
/// @param frame Current UI frame whose surface measures the text.
/// @param text Localized line to measure.
/// @param style Text style the line is drawn with.
/// @param width Row width the line wraps to.
/// @return The height the line needs in dp.
/// @throws std::bad_alloc when measuring allocates.
float message_height(const frame &frame, std::string_view text,
                     const text_style &style, float width) {
    if (text.empty()) {
        return 0.0F;
    }

    return frame.surfaces().text().measure_height(text, style, width);
}

/// The message line heights the editor adds below its fields.
struct editor_notes {
    float error = 0.0F;
    float pending = 0.0F;
};

/// The scrollable height of the editor body: its fixed rows plus the message
/// lines this frame really shows.
/// @param notes Heights measured for the two message lines.
/// @return The body height in dp.
float editor_content_height(const editor_notes &notes) {
    float height = engine::ui::row_height + editor_row_gap +
                   engine::ui::row_height + editor_row_gap + 20.0F +
                   editor_label_gap + editor_description_height +
                   editor_row_gap + engine::ui::row_height;

    if (notes.error > 0.0F) {
        height += editor_note_gap + notes.error;
    }

    if (notes.pending > 0.0F) {
        height += editor_note_gap + notes.pending;
    }

    return height;
}

/// Validates the fields and builds the definition the room receives.
/// @param state Read-only state consulted for this frame.
/// @return The validated definition, or nullopt with the reason stored in the
/// state's message line.
/// @throws std::bad_alloc when copying the strings allocates.
std::optional<item::definition> build_definition(items_admin_state &state) {
    const std::string_view trimmed = engine::core::trim_ascii(state.name);

    if (trimmed.empty()) {
        state.editor_error = engine::i18n::tr(key::itemsAdminNameRequired);
        return std::nullopt;
    }

    if (state.name.size() > item::item_name_capacity - 1) {
        state.editor_error = engine::i18n::tr(key::itemsAdminNameTooLong);
        return std::nullopt;
    }

    if (state.description.size() > item::item_description_capacity - 1) {
        state.editor_error =
            engine::i18n::tr(key::itemsAdminDescriptionTooLong);

        return std::nullopt;
    }

    const std::optional<item::location> where = selected_location(state);

    if (!where.has_value()) {
        state.editor_error = engine::i18n::tr(key::itemsAdminLocationRequired);
        return std::nullopt;
    }

    item::definition entry = state.draft;
    entry.name = std::string(trimmed);
    entry.description = state.description;
    entry.where = *where;

    return entry;
}
} // namespace

void items_admin_helpers::reset_editor(items_admin_state &state) {
    state.editing = false;
    state.draft = item::definition{};
    state.name.clear();
    state.description.clear();
    state.image_name.clear();
    state.image_sequence = 0;
    state.editor_error.clear();
    state.submitted = false;
    state.result_sequence = 0;
    state.location_labels.clear();
    state.location_values.clear();
    state.location_open = false;
    state.location_selected.reset();
}

void items_admin_helpers::open_add(items_admin_state &state, core::game &game) {
    reset_editor(state);
    snapshot_image_sequence(state, game);

    build_location_options(state, game, nullptr);

    state.editor_open = true;
}

void items_admin_helpers::open_edit(items_admin_state &state, core::game &game,
                                    const item::definition &entry) {
    reset_editor(state);

    state.editing = true;
    state.draft = entry;
    state.name = entry.name;
    state.description = entry.description;

    if (entry.has_image) {
        state.image_name =
            std::string(image_file_name(item::image_rel(entry.image_hash)));
    }

    build_location_options(state, game, &entry);

    snapshot_image_sequence(state, game);

    state.editor_open = true;
}

void play_view::draw_items_editor(core::game &game, frame &frame, bool open) {
    play_view &state = *this;
    items_admin_state &editor = state.items_admin();

    const float opacity = editor.editor.alpha();

    if (opacity <= 0.0F) {
        return;
    }

    play::driver *active = game.active_play_driver();

    play::room_driver *driver =
        active != nullptr ? active->as_room_driver() : nullptr;

    if (driver == nullptr) {
        return;
    }

    const bool covered = editor.remove.visible();

    const bool ready = open && editor.editor.revealed() && !covered;

    poll_image_result(editor, *driver);
    poll_save_result(editor, *driver);

    const bool uploading = driver->item_image_pending();

    const dialog_window shell{frame,
                              {
                                  .width = editor_window_width,
                                  .height = editor_window_height,
                                  .margin = play_modal_margin,
                              },
                              engine::i18n::tr(editor.editing
                                                   ? key::itemsAdminEditTitle
                                                   : key::itemsAdminAddTitle),
                              opacity,
                              open && editor.editor.revealed()};

    const rect area = shell.content();
    const rect footer = shell.footer_box();

    const rect body{
        .x = area.x,
        .y = area.y,
        .w = area.w,
        .h = std::max(0.0F, footer.y - editor_note_gap - area.y),
    };

    text_style note_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Left, 0.0F);

    note_style.wrap = true;

    const std::string_view pending_text = pending_label(editor, uploading);

    const editor_notes notes{
        .error = message_height(frame, editor.editor_error, note_style, body.w),
        .pending = message_height(frame, pending_text, note_style, body.w),
    };

    const float pending_height = notes.pending;

    const float content_height = editor_content_height(notes);

    const widget_id scroll_id = widget_key("play-items-editor-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, body, content_height);

    const float row_width =
        engine::ui::widget_detail::scroll_content_width(body, content_height);

    float y = body.y - offset;

    const rect image_row{
        .x = body.x,
        .y = y,
        .w = row_width,
        .h = engine::ui::row_height,
    };

    draw_image_row(game, frame, editor, *driver,
                   split_row(image_row, y, row_share{editor_label_share}),
                   ready, opacity);

    y += engine::ui::row_height + editor_row_gap;

    const row_boxes name_row = split_row(
        {.x = body.x, .y = y, .w = row_width, .h = engine::ui::row_height}, y,
        row_share{editor_label_share});

    screen_helpers::field_label(frame, name_row.label,
                                engine::i18n::tr(key::itemsAdminName), opacity);

    frame.text_fields().text_input(
        widget_key("play-items-name"), name_row.control, editor.name,
        item::item_name_capacity - 1, false, opacity);

    y += engine::ui::row_height + editor_row_gap;

    screen_helpers::field_label(
        frame, {.x = body.x, .y = y, .w = row_width, .h = 20.0F},
        engine::i18n::tr(key::itemsAdminDescription), opacity);

    y += 20.0F + editor_label_gap;

    frame.text_areas().text_area(
        widget_key("play-items-description"),
        {.x = body.x, .y = y, .w = row_width, .h = editor_description_height},
        editor.description, item::item_description_capacity - 1, ready,
        opacity);

    y += editor_description_height + editor_row_gap;

    const row_boxes location_row = split_row(
        {.x = body.x, .y = y, .w = row_width, .h = engine::ui::row_height}, y,
        row_share{editor_label_share});

    screen_helpers::field_label(frame, location_row.label,
                                engine::i18n::tr(key::itemsAdminLocation),
                                opacity);

    if (!editor.location_values.empty()) {
        dropdown_state pick{
            .open = editor.location_open,
            .selected = editor.location_selected,
        };

        form_helpers::dropdown_field(
            frame, widget_key("play-items-location"), location_row.control,
            editor.location_labels, pick, [](int) {},
            ready && !editor.submitted, opacity);

        editor.location_open = pick.open;
        editor.location_selected = pick.selected;
    } else {
        screen_helpers::label_elided(
            frame, location_row.control,
            engine::i18n::tr(key::itemsAdminLocationRequired),
            theme::small_size, theme::secondary.scaled_alpha(opacity));
    }

    y += engine::ui::row_height;

    if (notes.error > 0.0F) {
        y += editor_note_gap;

        frame.surfaces().text().draw(
            frame.surfaces().draw(), editor.editor_error,
            {.x = body.x, .y = y, .w = row_width, .h = notes.error},
            note_style);

        y += notes.error;
    }

    if (pending_height > 0.0F) {
        y += editor_note_gap;

        frame.surfaces().text().draw(
            frame.surfaces().draw(), pending_text,
            {.x = body.x, .y = y, .w = row_width, .h = pending_height},
            note_style);
    }

    frame.scrolling().scroll_area_end(
        scroll_id, body, {.content_height = content_height, .offset = offset},
        opacity);

    const bool saveable = !editor.submitted && !uploading;

    const dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = engine::i18n::tr(key::commonSave),
            .cancel = engine::i18n::tr(key::commonCancel),
        },
        {
            .confirm_primary = true,
            .confirm_enabled = saveable,
            .opacity = opacity,
        },
        widget_key("play-items-save"), widget_key("play-items-cancel"));

    const bool cancelled =
        form_helpers::dialog_cancelled(frame, action == dialog_action::Cancel);

    if (cancelled) {
        editor.editor_open = false;
        editor.editor_error.clear();
        return;
    }

    if (action == dialog_action::Confirm && ready && saveable) {
        const std::optional<item::definition> entry = build_definition(editor);

        if (entry.has_value()) {
            editor.editor_error.clear();
            editor.submitted = true;
            editor.result_sequence = driver->item_feedback_generation();

            if (editor.editing) {
                driver->submit_item_update(*entry);
            } else {
                driver->submit_item_create(*entry);
            }
        }
    }
}
} // namespace manotete::game::ui
