#include "mano/game/ui/screens.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/core/anim.h"
#include "mano/engine/core/utf8.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/package.h"
#include "mano/game/data/rename.h"
#include "mano/game/editor/editor.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/map_edit_actions.h"
#include "mano/game/ui/map_edit_canvas.h"
#include "mano/game/ui/map_edit_layout.h"
#include "mano/game/ui/map_links.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/screen_assets.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

namespace {

using engine::i18n::tr;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::rgb;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_key;

constexpr float body_top_gap = 16.0f;
constexpr float meta_share = 0.33f;
constexpr float canvas_gap = 12.0f;
constexpr float meta_padding = 16.0f;
constexpr float thumb_size = 160.0f;
constexpr int thumb_image_radius = 9;

constexpr float meta_name_top = row_gap;

constexpr float meta_thumb_row_top =
    meta_name_top + engine::ui::row_height + row_gap;

// The background block hangs a caption band and a fixed number of text lines
// under the name row; the box height only exists once the text engine has
// baked its line height, so the rows below shift at draw time.
constexpr int meta_background_lines = 7;

constexpr float meta_background_top = meta_thumb_row_top;

constexpr float meta_thumb_top =
    meta_thumb_row_top + engine::ui::row_height + row_gap;

constexpr float meta_music_top =
    meta_thumb_top + thumb_size + engine::ui::theme::stroke * 2.0f + row_gap;

constexpr float meta_spawn_top =
    meta_music_top + engine::ui::row_height + row_gap;

constexpr float meta_empty_gap = 8.0f;

// The toolkit centres a 16dp caption 2dp above the reference layout's block
// field row, so block rows nudge the caption box down while flex rows do not.
constexpr float field_caption_shift = 2.0f;

void draw_caption(frame_state &frame, const rect &box, std::string_view text,
                  float shift) {
    label(frame, {box.x, box.y + shift, box.w, box.h}, text,

          static_cast<int>(engine::ui::theme::small_size),
          engine::ui::theme::secondary);
}

void field_caption(frame_state &frame, const rect &box, std::string_view text) {
    draw_caption(frame, box, text, field_caption_shift);
}

void flex_caption(frame_state &frame, const rect &box, std::string_view text) {
    draw_caption(frame, box, text, 0.0f);
}

/** Fills the localized `%s` of a message with the name the player typed,
    keeping the truncation on a UTF-8 boundary. */
void report_name_error(core::state &game, std::string_view reason,
                       const std::string &name) {
    const std::string format(engine::i18n::tr(reason));
    const int needed = std::snprintf(nullptr, 0, format.c_str(), name.c_str());

    if (needed <= 0) {
        editor::set_message(game.map_editor.message.data(), "");

        return;
    }

    std::string message(static_cast<std::size_t>(needed) + 1, '\0');

    std::snprintf(message.data(), message.size(), format.c_str(), name.c_str());
    message.resize(static_cast<std::size_t>(needed));

    constexpr std::size_t limit = core::message_capacity - 1;

    if (message.size() > limit) {
        message.resize(engine::core::utf8_previous(message, limit + 1));
    }

    editor::set_message(game.map_editor.message.data(), message.c_str());
}

/** Commits the name field once it loses focus or its edit is submitted; the
    rename moves the folder and follows into every reference, or changes
    nothing and reports why. */
void commit_map_name(core::state &game, map_state &view, data::map &map_data) {
    const std::string_view raw{view.name.data()};

    if (raw == map_data.name) {
        return;
    }

    const std::string value = data::name_trim(raw);

    if (value == map_data.name && value == map_data.id) {
        store_text(view.name.data(), view.name.size(), map_data.name);

        return;
    }

    const std::string old_id = map_data.id;

    const std::string_view failure =
        data::map_rename(*game.data, game.map_editor.map_index, value);

    if (!failure.empty()) {
        report_name_error(game, failure, value);

        return;
    }

    game.map_editor.message[0] = '\0';

    if (old_id != map_data.id) {
        const auto remembered = game.map_editor.floor_memory.find(old_id);

        if (remembered != game.map_editor.floor_memory.end()) {
            const float floor = remembered->second;
            game.map_editor.floor_memory.erase(remembered);
            game.map_editor.floor_memory[map_data.id] = floor;
        }
    }

    store_text(view.name.data(), view.name.size(), map_data.name);
}

/** Commits the background field once it loses focus; the text is free-form, so
    it stores verbatim and rewrites the map's JSON without the rename cascade.
 */
void commit_map_background(core::state &game, map_state &view,
                           data::map &map_data) {
    const std::string value =
        buffer_text(view.background.data(), view.background.size());

    view.background_edited = false;

    if (value == map_data.background) {
        return;
    }

    map_data.background = value;
    view.background_sync = value;
    game.data->map_save(map_data);
}

map_layout measure_layout(const frame_state &frame) {
    const rect area = page_body(frame, body_top_gap);
    const float meta_width = area.w * meta_share;

    map_layout layout;
    layout.meta = {area.x, area.y, meta_width, area.h};

    layout.canvas = {area.x + meta_width + canvas_gap, area.y,
                     area.w - meta_width - canvas_gap, area.h};

    layout.meta_scroll = layout.meta.inset(engine::ui::theme::stroke);
    layout.meta_content = layout.meta_scroll.inset(meta_padding);
    layout.canvas_inner = layout.canvas.inset(engine::ui::theme::stroke);

    layout.canvas_hot = {layout.canvas_inner.x, layout.canvas_inner.y,
                         layout.canvas.w, layout.canvas.h};

    return layout;
}

int scene_at(const std::vector<link_card> &places, float x, float y) {
    for (std::size_t index = places.size(); index-- > 0;) {
        const link_card &place = places[index];

        if (place.visible && x >= place.x && x < place.x + place.width &&
            y >= place.y && y < place.y + place.height) {
            return static_cast<int>(index);
        }
    }

    return -1;
}

void draw_meta(core::state &game, frame_state &frame, map_state &view,
               core::map_editor_state &editor, const map_layout &layout,
               data::map &map_data, bool assets_ready) {
    const rect area = layout.meta_content;
    const std::string_view message{editor.message.data()};

    text_style muted_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::secondary);

    muted_style.wrap = true;

    const float muted_height =
        map_data.scenes.empty()
            ? frame.text->measure_height(tr(engine::i18n::key::mapNoScenes),
                                         muted_style, area.w)
            : 0.0f;

    // The background box wraps `meta_background_lines` lines of the body font,
    // so the rows below it shift by the height the current font produces.
    text_style background_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text,
        text_align::Left);

    background_style.wrap = true;

    const float background_box_height =
        static_cast<float>(meta_background_lines) *
            frame.text->line_height(background_style) +
        2.0f * engine::ui::text_box_padding_y;

    const float background_shift =
        engine::ui::row_height + background_box_height + row_gap;

    const float thumb_row_top = meta_thumb_row_top + background_shift;
    const float thumb_top = meta_thumb_top + background_shift;
    const float music_row_top = meta_music_top + background_shift;
    const float spawn_row_top = meta_spawn_top + background_shift;

    float content_height = music_row_top + engine::ui::row_height;

    if (!map_data.scenes.empty()) {
        content_height = spawn_row_top + engine::ui::row_height;
    } else {
        content_height += meta_empty_gap + muted_height;
    }

    text_style message_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::secondary);

    message_style.wrap = true;

    const float message_height =
        message.empty()
            ? 0.0f
            : frame.text->measure_height(message, message_style, area.w);

    const float message_top = content_height + row_gap;

    if (!message.empty()) {
        content_height += row_gap + message_height;
    }

    frame.draw->fill_rounded(layout.meta, canvas_face,
                             corners{engine::ui::theme::panel_radius});

    frame.draw->stroke(layout.meta, engine::ui::theme::border,
                       corners{engine::ui::theme::panel_radius},

                       engine::ui::theme::stroke);

    // The focused background area owns the wheel over its box once its text
    // overflows, so the meta panel defers to it before drawing; the box sits
    // where last frame's scroll put it, one frame of lag a wheel roll cannot
    // notice.
    const engine::ui::widget_id background_id = widget_key("map-background");

    if (frame.focus_id == background_id && frame.interactive &&
        !frame.blocked) {
        const std::string background_text =
            buffer_text(view.background.data(), view.background.size());

        if (engine::ui::text_area_height(
                frame, background_text,
                area.w - 2.0f * engine::ui::text_box_padding_x,
                background_style) >
            background_box_height - 2.0f * engine::ui::text_box_padding_y) {
            frame.popup_wheel_area = {
                area.x,
                area.y - frame.state(widget_key("map-meta")).scroll_shown +
                    meta_background_top + engine::ui::row_height,
                area.w, background_box_height};
        }
    }

    const float offset = engine::ui::scroll_area(
        frame, widget_key("map-meta"), layout.meta_scroll, content_height);

    const float top = area.y - offset;

    const row_boxes name_row = split_row(area, top + meta_name_top);
    field_caption(frame, name_row.label, tr(engine::i18n::key::mapName));

    const engine::ui::text_input_result name_result =
        text_field(frame, widget_key("map-name"), name_row.control, view.name);

    if (name_result.submitted || !name_result.focused) {
        commit_map_name(game, view, map_data);
    }

    // The map's background is the buffer's to lose: refill it only when the
    // stored text changed underneath, and commit on focus loss like the name
    // field, so typing never rewrites the map's JSON every frame.
    if (view.background_sync != map_data.background) {
        store_text(view.background.data(), view.background.size(),
                   map_data.background);

        view.background_sync = map_data.background;
        view.background_edited = false;
    }

    flex_caption(
        frame,
        {area.x, top + meta_background_top, area.w, engine::ui::row_height},

        tr(engine::i18n::key::mapBackground));

    const rect background_box{
        area.x, top + meta_background_top + engine::ui::row_height, area.w,
        background_box_height};

    std::string background_value =
        buffer_text(view.background.data(), view.background.size());

    const engine::ui::text_input_result background_result =
        engine::ui::text_area(frame, background_id, background_box,
                              background_value, view.background.size() - 1);

    if (background_result.changed) {
        store_text(view.background.data(), view.background.size(),
                   background_value);

        view.background_edited = true;
    }

    if (view.background_edited && !background_result.focused) {
        commit_map_background(game, view, map_data);
    }

    const row_boxes thumb_row = split_row(area, top + thumb_row_top);
    flex_caption(frame, thumb_row.label, tr(engine::i18n::key::mapThumbnail));

    const std::string_view upload = tr(engine::i18n::key::mapUploadThumbnail);
    const float upload_width = button_width(frame, upload);

    if (engine::ui::button(frame, widget_key("map-thumb-upload"),

                           {thumb_row.control.x, thumb_row.control.y,
                            upload_width, engine::ui::row_height},

                           upload)) {
        core::open_dialog(game, core::dialog_kind::MapThumbnail,
                          engine::i18n::key::filterImages, "jpg;jpeg;png;webp");
    }

    const rect thumb{area.x, top + thumb_top,
                     thumb_size + engine::ui::theme::stroke * 2.0f,
                     thumb_size + engine::ui::theme::stroke * 2.0f};

    frame.draw->fill_rounded(thumb, engine::ui::theme::surface,
                             corners{engine::ui::theme::card_radius});

    frame.draw->stroke(thumb, engine::ui::theme::border,
                       corners{engine::ui::theme::card_radius},

                       engine::ui::theme::stroke);

    if (!assets_ready) {
        label(frame, thumb.inset(engine::ui::theme::stroke),
              tr(engine::i18n::key::loadingTitle), engine::ui::theme::body_size,
              engine::ui::theme::secondary, text_align::Center);
    } else {
        engine::ui::image_style photo;
        photo.tint = fade_color(rgb(0xFFFFFF), view.canvas_fade.current);
        photo.radius = corners{static_cast<float>(thumb_image_radius)};
        photo.cover = true;

        draw_image(frame, load_image(game, map_data.thumbnail),
                   thumb.inset(engine::ui::theme::stroke), photo);
    }

    const row_boxes music_row = split_row(area, top + music_row_top);
    flex_caption(frame, music_row.label, tr(engine::i18n::key::mapMusic));

    const std::string_view manage = tr(engine::i18n::key::mapManageMusic);
    const float manage_width = button_width(frame, manage);

    if (engine::ui::button(frame, widget_key("map-music-manage"),

                           {music_row.control.right() - manage_width,
                            music_row.control.y, manage_width,
                            engine::ui::row_height},

                           manage)) {
        editor.music_modal_open = true;
    }

    if (map_data.scenes.empty()) {
        label(frame,

              {area.x,
               top + music_row_top + engine::ui::row_height + meta_empty_gap,
               area.w, muted_height},

              tr(engine::i18n::key::mapNoScenes), engine::ui::theme::body_size,
              engine::ui::theme::secondary, text_align::Left);
    } else {
        const row_boxes spawn_row = split_row(area, top + spawn_row_top);

        field_caption(frame, spawn_row.label,
                      tr(engine::i18n::key::mapSpawnPoint));

        const int scene_count = static_cast<int>(map_data.scenes.size());
        int selected = std::clamp(map_data.spawn_scene, 0, scene_count - 1);
        const engine::ui::widget_id spawn_id = widget_key("dd-spawn");

        engine::ui::dropdown_button(
            frame, spawn_id, spawn_row.control,
            map_data.scenes[static_cast<std::size_t>(selected)].name,
            view.spawn_open);

        if (view.spawn_open || frame.state(spawn_id).reveal > 0.0f) {
            std::vector<std::string> options;
            options.reserve(map_data.scenes.size());

            for (const data::scene &item : map_data.scenes) {
                options.push_back(item.name);
            }

            panel_block covered(frame);
            covered.cover(view.spawn_open, spawn_row.control, options.size());

            const int picked =
                dropdown_animated(frame, spawn_id, spawn_row.control, options,
                                  selected, view.spawn_open);

            if (picked >= 0) {
                map_data.spawn_scene = picked;
                game.data->map_save(map_data);
            }
        }
    }

    if (!message.empty()) {
        frame.text->draw(*frame.draw, message,
                         {area.x, top + message_top, area.w, message_height},

                         message_style);
    }

    engine::ui::scroll_area_end(frame, widget_key("map-meta"),
                                layout.meta_scroll, content_height, offset);
}

} // namespace

void draw_map_edit(core::state &game) {
    frame_state &frame = game.ui->frame();
    core::map_editor_state &editor = game.map_editor;
    data::map *map_data = editor::current_map(game);

    if (map_data == nullptr) {
        frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);
        editor::enter_map_list(game);

        return;
    }

    if (!game.map_view) {
        game.map_view = std::make_unique<map_state>();
    }

    map_state &view = *game.map_view;
    const map_layout layout = measure_layout(frame);

    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    bool assets_ready = view.canvas_ready;

    if (!assets_ready) {
        assets_ready = screen_assets_ready(game, core::screen::MapEdit);
        view.canvas_ready = assets_ready;
    }

    view.canvas_fade.target = assets_ready ? 1.0f : 0.0f;
    advance_fade(frame, view.canvas_fade);

    if (view.synced_map != editor.map_index || view.meta_signature.empty()) {
        view.lines.clear();
        view.floor_open = false;
        view.spawn_open = false;

        if (editor.music_preview_index != SIZE_MAX) {
            stop_music_preview(game);
        }

        editor.music_modal_open = false;
    }

    const std::vector<float> floors = map_data->floors();

    sync_meta(game, view, editor, *map_data, floors);

    if (editor.has_floor) {
        editor.floor_memory[map_data->id] = editor.floor_y;
    }

    if (!editor.music_modal_open && editor.music_preview_index != SIZE_MAX) {
        stop_music_preview(game);
    }

    const bool delete_open = game.delete_confirm_open;

    const bool message_open =
        game.package_modal_active == core::package_modal::Message;

    view.context_menu.target = editor.context_menu_open ? 1.0f : 0.0f;
    view.delete_modal.target = delete_open ? 1.0f : 0.0f;
    view.music_modal.target = editor.music_modal_open ? 1.0f : 0.0f;
    view.package_message_modal.target = message_open ? 1.0f : 0.0f;
    advance_fade(frame, view.context_menu);
    advance_fade(frame, view.delete_modal);
    advance_fade(frame, view.music_modal);
    advance_fade(frame, view.package_message_modal);

    const bool blocking = delete_open || view.delete_modal.current > 0.0f ||
                          editor.music_modal_open ||
                          view.music_modal.current > 0.0f || message_open ||
                          view.package_message_modal.current > 0.0f;

    if (!frame.blocked && consume_escape(frame) && game.import_job == nullptr &&
        !game.package_busy) {
        if (delete_open) {
            game.delete_confirm_open = false;
        } else if (game.package_modal_active != core::package_modal::None) {
            core::close_package_modal(game);
        } else if (editor.music_modal_open || view.music_modal.current > 0.0f) {
            editor.music_modal_open = false;
        } else if (editor.context_menu_open) {
            editor.context_menu_open = false;
        } else if (view.floor_open || view.spawn_open) {
            view.floor_open = false;
            view.spawn_open = false;
        } else if (frame.focus_id != 0) {
            frame.focus_id = 0;
        } else {
            editor.panning = false;
            editor.context_menu_open = false;
            view.floor_open = false;
            view.spawn_open = false;
            stop_music_preview(game);
            core::set_screen(game, core::screen::MapList);
        }
    }

    std::optional<input_block> guard;

    if (blocking) {
        guard.emplace(frame);
        view.floor_open = false;
        view.spawn_open = false;

        if (delete_open || message_open) {
            editor.context_menu_open = false;
        }
    }

    const std::string_view export_label = tr(engine::i18n::key::commonExport);
    const float export_width = button_width(frame, export_label);

    if (page_header(frame, tr(engine::i18n::key::mapEdit))) {
        editor.music_modal_open = false;
        editor.context_menu_open = false;
        view.floor_open = false;
        view.spawn_open = false;
        stop_music_preview(game);
        core::set_screen(game, core::screen::MapList);
    }

    if (engine::ui::button(frame, widget_key("map-export"),
                           header_action_box(frame, export_width),
                           export_label)) {
        core::open_save_dialog(
            game, core::dialog_kind::MapExport,
            engine::i18n::key::packageFilterMap, "manomap",
            core::package_export_filename(map_data->name, map_data->id,
                                          data::map_package_extension));
    }

    draw_meta(game, frame, view, editor, layout, *map_data, assets_ready);
    sync_canvas(frame, view, editor, *map_data);

    const rect floor_box{layout.canvas_inner.x + floor_left,
                         layout.canvas_inner.y + floor_top, floor_width,
                         engine::ui::row_height};

    const rect coordinates_box{layout.canvas_inner.right() - coordinates_right -
                                   coordinates_width,
                               layout.canvas_inner.y + coordinates_top,
                               coordinates_width, coordinates_height};

    panel_block floor_covered(frame);

    if (assets_ready) {
        floor_covered.cover(view.floor_open, floor_box, floors.size());
    }

    const bool area_hover = frame.interactive && !frame.blocked &&
                            assets_ready &&
                            layout.canvas_hot.contains(frame.mouse);

    const bool pointing = area_hover && !floor_box.contains(frame.mouse) &&
                          !coordinates_box.contains(frame.mouse);

    const float unit = editor::map_scale * editor.zoom_shown;
    const float previous_zoom = editor.zoom_shown;

    if (area_hover && !editor.context_menu_open && frame.touch.pinching &&
        frame.touch.zoom_scale > 0.0f) {
        const float target = std::clamp(editor.zoom * frame.touch.zoom_scale,
                                        editor::zoom_min, editor::zoom_max);

        if (target != editor.zoom) {
            editor.zoom = target;

            editor.zoom_anchor_x =
                frame.touch.zoom_anchor.x - layout.canvas_inner.x;

            editor.zoom_anchor_y = frame.touch.zoom_anchor.y -
                                   layout.canvas_inner.y - editor::map_top;
        }
    }

    if (area_hover && !editor.context_menu_open && !frame.wheel_used &&
        frame.wheel != 0.0f) {
        const float target =
            std::clamp(editor.zoom * std::pow(editor::zoom_step, frame.wheel),
                       editor::zoom_min, editor::zoom_max);

        if (target != editor.zoom) {
            editor.zoom = target;
            editor.zoom_anchor_x = frame.mouse.x - layout.canvas_inner.x;

            editor.zoom_anchor_y =
                frame.mouse.y - layout.canvas_inner.y - editor::map_top;

            frame.wheel_used = true;
        }
    }

    editor.zoom_shown = engine::core::ease(editor.zoom_shown, editor.zoom,
                                           frame.dt, editor::zoom_ease_rate);

    if (editor.zoom_shown != previous_zoom && previous_zoom > 0.0f) {
        const float zoom_ratio = editor.zoom_shown / previous_zoom;

        editor.pan_x = editor.zoom_anchor_x -
                       (editor.zoom_anchor_x - editor.pan_x) * zoom_ratio;

        editor.pan_y = editor.zoom_anchor_y +
                       (editor.pan_y - editor.zoom_anchor_y) * zoom_ratio;
    }

    if (pointing && !editor.context_menu_open && frame.middle_pressed) {
        editor.panning = true;
        editor.drag_mouse_x = frame.mouse.x;
        editor.drag_mouse_y = frame.mouse.y;
    }

    if (editor.panning) {
        if (frame.middle_down) {
            editor.pan_x += frame.mouse.x - editor.drag_mouse_x;
            editor.pan_y += frame.mouse.y - editor.drag_mouse_y;
            editor.drag_mouse_x = frame.mouse.x;
            editor.drag_mouse_y = frame.mouse.y;
        } else {
            editor.panning = false;
        }
    }

    if (pointing && !editor.context_menu_open && frame.touch.panning) {
        editor.pan_x += frame.touch.pan_delta.x;
        editor.pan_y += frame.touch.pan_delta.y;
    }

    const float ratio = editor.zoom_shown / editor::zoom_max;

    const float layout_mouse_x =
        (frame.mouse.x - layout.canvas_inner.x - editor.pan_x) / ratio;

    const float layout_mouse_y = (frame.mouse.y - layout.canvas_inner.y -
                                  editor.pan_y - editor::map_top) /
                                 ratio;

    if (pointing && !editor.context_menu_open && frame.right_pressed) {
        editor.context_menu_x = frame.mouse.x - layout.canvas_inner.x;
        editor.context_menu_y = frame.mouse.y - layout.canvas_inner.y;

        editor.context_scene_index =
            scene_at(view.places, layout_mouse_x, layout_mouse_y);

        editor.context_world_x = (editor.context_menu_x - editor.pan_x) / unit;

        editor.context_world_z =
            -(editor.context_menu_y - editor.pan_y - editor::map_top) / unit;

        editor.context_menu_open = true;
    }

    const int hovered =
        pointing ? scene_at(view.places, layout_mouse_x, layout_mouse_y) : -1;

    const bool card_pressed =
        hovered >= 0 && frame.mouse_down && frame.pressed_id == 0;

    if (pointing && frame.mouse_released && frame.pressed_id == 0 &&
        hovered >= 0 && !editor.context_menu_open) {
        editor.scene_index = static_cast<std::size_t>(hovered);
        editor.panning = false;
        editor.context_menu_open = false;
        editor.adjacent_add_index = 0;
        editor.adjacent_add_open = false;
        editor.music_modal_open = false;
        editor.message[0] = '\0';
        view.floor_open = false;
        view.spawn_open = false;
        stop_music_preview(game);
        core::set_screen(game, core::screen::SceneEdit);
    }

    canvas_camera camera{layout.canvas_inner, editor.pan_x, editor.pan_y, ratio,
                         view.canvas_fade.current};

    draw_canvas_body(game, frame, view, *map_data, layout, camera, assets_ready,
                     hovered, card_pressed);

    draw_floor_dropdown(frame, editor, view, layout, assets_ready, floors);
    draw_coordinates(frame, layout, editor, unit, assets_ready);
    draw_context_menu(game, frame, editor, view, *map_data, layout);

    guard.reset();
    draw_modals(game, frame, view);
}

} // namespace mano::game::ui
