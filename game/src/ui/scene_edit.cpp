#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_edit_adjacent.h"
#include "manotete/game/ui/scene_edit_form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::i18n::tr;
using engine::ui::color;
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float pi = std::numbers::pi_v<float>;

constexpr float body_top_gap = 16.0f;
constexpr float panel_padding = 16.0f;

constexpr float preview_width = 384.0f;
constexpr float preview_height = 216.0f;
constexpr float preview_radius = 10.0f;
constexpr float import_height = 38.0f;
constexpr float checkbox_size = 24.0f;

constexpr float section_gap = 20.0f;

struct scene_layout {
    rect panel;
    rect inner;
    rect scroll;
    float content_x = 0.0f;
    float content_w = 0.0f;
    float content_top = 0.0f;
};

scene_layout measure_layout(const frame_state &frame) {
    scene_layout layout;
    layout.panel = page_body(frame, body_top_gap);
    layout.inner = layout.panel.inset(engine::ui::theme::stroke);
    layout.content_x = layout.inner.x + panel_padding;

    layout.content_w = layout.inner.w - (panel_padding * 2.0f);

    layout.content_top = layout.inner.y + panel_padding;

    layout.scroll = {
        .x = layout.content_x,
        .y = layout.inner.y - 2.0f,
        .w = layout.inner.right() - layout.content_x,
        .h = layout.inner.h + 1.0f,
    };

    return layout;
}

void sync_fields(scene_state &view, const data::scene &item) {
    // The buffer may be shorter than a stored name, so never split a code
    // point.
    engine::core::utf8_prefix(item.name, data::name_capacity, view.name.data(),
                              view.name.size());

    store_formatted(view.x, "{:.2f}", static_cast<double>(item.position.at(0)));

    store_formatted(view.y, "{:.2f}", static_cast<double>(item.position.at(1)));

    store_formatted(view.z, "{:.2f}", static_cast<double>(item.position.at(2)));

    store_formatted(view.yaw, "{:.1f}",
                    static_cast<double>(item.yaw * 180.0f / pi));
}

void apply_position(core::state &game, data::map &map_data, data::scene &item,
                    std::size_t axis, std::string_view text) {
    const std::optional<float> value = editor::parse_finite_float(text);

    if (!value.has_value() ||
        !(std::fabs(*value - item.position.at(axis)) > 0.0001f)) {
        return;
    }

    item.position.at(axis) = *value;
    std::ignore = game.data->map_save(map_data);
    game.map_editor.floor_y = {};
}

void apply_yaw(core::state &game, data::map &map_data, data::scene &item,
               std::string_view text) {
    const std::optional<float> degrees = editor::parse_finite_float(text);

    if (!degrees.has_value() ||
        !(std::fabs(*degrees - (item.yaw * 180.0f / pi)) > 0.0001f)) {
        return;
    }

    item.yaw = *degrees * pi / 180.0f;
    std::ignore = game.data->map_save(map_data);
}

std::vector<std::string> music_labels(const data::map &map_data) {
    std::vector<std::string> labels;
    labels.reserve(map_data.musics.size() + 1);
    labels.emplace_back(tr(engine::i18n::key::musicGlobal));

    std::ranges::transform(
        map_data.musics, std::back_inserter(labels),
        [](const data::music_track &item) { return item.name; });

    return labels;
}

/** The labels the open music panel draws; a panel can stay open for many
    frames, so they are shared with the popup and rebuilt only when the track
    list or the language behind them changes. */
std::shared_ptr<const std::vector<std::string>>
cached_music_labels(scene_state &view, const data::map &map_data) {
    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

    key = engine::core::fnv1a(map_data.id, key);

    for (const data::music_track &track : map_data.musics) {
        key = engine::core::fnv1a(track.id, key);
        key = engine::core::fnv1a(track.name, key);
    }

    if (view.music_labels == nullptr || view.music_labels_key != key) {
        view.music_labels = std::make_shared<const std::vector<std::string>>(
            music_labels(map_data));

        view.music_labels_key = key;
    }

    return view.music_labels;
}

int music_selected(const data::map &map_data, const data::scene &item) {
    const std::optional<std::size_t> index =
        map_data.music_index(item.music_id);

    if (!index.has_value()) {
        return 0;
    }

    return static_cast<int>(*index) + 1;
}

std::string_view music_label(const data::map &map_data,
                             const data::scene &item) {
    const std::optional<std::size_t> index =
        map_data.music_index(item.music_id);

    if (!index.has_value()) {
        return tr(engine::i18n::key::musicGlobal);
    }

    return map_data.musics.at(*index).name;
}

std::string music_id(const data::map &map_data, int picked) {
    if (picked <= 0 ||
        static_cast<std::size_t>(picked) > map_data.musics.size()) {
        return {};
    }

    return map_data.musics.at(static_cast<std::size_t>(picked) - 1).id;
}

void draw_preview(core::state &game, frame_state &frame, scene_state &view,
                  const rect &box, const data::scene &item) {
    frame.draw->fill_rounded(box, engine::ui::theme::surface,
                             engine::ui::uniform_corners(preview_radius));

    frame.draw->stroke(box, engine::ui::theme::border,
                       engine::ui::uniform_corners(preview_radius),
                       engine::ui::theme::stroke);

    const rect inner = box.inset(engine::ui::theme::stroke);

    if (!view.preview_ready) {
        label(frame, inner, tr(engine::i18n::key::loadingTitle), 18,
              engine::ui::theme::secondary, text_align::Center);

        return;
    }

    const engine::gpu::texture_id texture =
        editor::resolve_texture(game, item.image);

    if (texture == engine::gpu::texture_none) {
        return;
    }

    const auto [image_width, image_height] = game.gpu->texture_size(texture);

    if (image_width <= 0 || image_height <= 0) {
        return;
    }

    const float aspect =
        static_cast<float>(image_width) / static_cast<float>(image_height);

    const auto fit_width = static_cast<float>(image_width);
    const auto fit_height = static_cast<float>(image_height);

    const rect fit_area = inner.inset(engine::ui::theme::stroke);

    if (fit_area.empty()) {
        return;
    }

    const float scale =
        std::min(fit_area.w / fit_width, fit_area.h / fit_height);

    const float image_w = std::max(1.0f, std::round(fit_width * scale));
    const float image_h = std::max(1.0f, std::round(fit_height * scale));

    const rect target{
        .x = inner.x + std::round((inner.w - image_w) * 0.5f),
        .y = inner.y + std::round((inner.h - image_h) * 0.5f),
        .w = image_w,
        .h = image_h,
    };

    engine::ui::image_style style;
    style.cover = false;

    style.tint = color{
        .r = 255,
        .g = 255,
        .b = 255,
        .a = static_cast<std::uint8_t>(view.preview_fade.current * 255.0f),
    };

    frame.draw->image(texture, target, style, aspect);
}

void draw_music_row(core::state &game, frame_state &frame, scene_state &view,
                    data::map &map_data, data::scene &item, const rect &area,
                    float top, panel_block &covered) {
    const row_boxes row = split_row(area, top);

    field_label(frame, row.label, tr(engine::i18n::key::sceneMusic), 1.0f,
                field_caption_shift);

    const widget_id id = widget_key("dd-music");

    // The option labels are only needed while the panel is open or fading.
    if (!view.music_open && frame.state(id).reveal <= 0.0f) {
        engine::ui::dropdown_button(frame, id, row.control,
                                    music_label(map_data, item),
                                    view.music_open);

        return;
    }

    const std::shared_ptr<const std::vector<std::string>> labels =
        cached_music_labels(view, map_data);

    dropdown_state state{
        .open = view.music_open,
        .selected = music_selected(map_data, item),
    };

    covered.cover(state.open, row.control, labels->size());

    dropdown_field(frame, id, row.control, labels, state,
                   [&game, &map_data, &item](int picked) {
                       const std::string track_id = music_id(map_data, picked);

                       if (item.music_id != track_id) {
                           item.music_id = track_id;
                           std::ignore = game.data->map_save(map_data);
                       }
                   });

    view.music_open = state.open;
}

void draw_echo_row(core::state &game, frame_state &frame, data::map &map_data,
                   data::scene &item, const rect &area, float top) {
    const row_boxes row = split_row(area, top);

    field_label(frame, row.label, tr(engine::i18n::key::sceneIndoorEcho), 1.0f,
                field_caption_shift);

    const rect row_box{
        .x = area.x,
        .y = top,
        .w = area.w,
        .h = engine::ui::row_height,
    };

    const widget_id row_id = widget_key("scene-indoor-echo-row");

    if (engine::ui::pressable(frame, row_id, row_box, frame.state(row_id),
                              true)) {
        item.indoor_echo = !item.indoor_echo;
        std::ignore = game.data->map_save(map_data);
    }

    const rect box{
        .x = row.control.x,
        .y = row.control.y + ((row.control.h - checkbox_size) * 0.5f),
        .w = checkbox_size,
        .h = checkbox_size,
    };

    engine::ui::checkbox(frame, widget_key("scene-indoor-echo"), box,
                         item.indoor_echo);
}
} // namespace

/** Reset the preview state when the editor moved to another scene, returning
    the scroll region to its top so the next scene opens at its name field
    rather than wherever the previous scene left the offset. */
void sync_scene_switch(core::state &game, frame_state &frame, scene_state &view,
                       const core::map_editor_state &editor,
                       data::scene &item) {
    const bool scene_changed = view.synced_scene != editor.scene_index;

    if (scene_changed) {
        engine::ui::scroll_reset(frame, widget_key("scene-scroll"));

        view.synced_scene = editor.scene_index;
        view.preview_ready = false;
        view.preview_fade.current = 0.0f;
        view.preview_fade.target = 0.0f;
        view.adjacent = {};
        view.adjacent_open = false;
        sync_fields(view, item);
    }

    if (!scene_changed && !view.preview_ready) {
        view.preview_ready = screen_assets_ready(game, core::screen::SceneEdit);
    }
}

/** Escape closes the dialog first, then focus, then menus, then the screen. */
void handle_scene_escape(core::state &game, frame_state &frame,
                         core::map_editor_state &editor, scene_state &view,
                         bool blocking) {
    if (frame.blocked || !consume_escape(frame)) {
        return;
    }

    if (blocking) {
        // A dialog that is still fading in or out takes no input.
        if (editor.adjacent_add_open && view.adjacent_modal.current >= 1.0f) {
            close_adjacent_dialog(game, view);
        }

        return;
    }

    if (frame.focus_id != 0) {
        frame.focus_id = 0;
        return;
    }

    if (view.music_open || view.adjacent_open) {
        view.music_open = false;
        view.adjacent_open = false;
        return;
    }

    view.adjacent = {};
    editor.adjacent_add_open = false;
    editor.adjacent_add_index = 0;
    core::set_screen(game, core::screen::MapEdit);
}

void draw_scene_edit(core::state &game) {
    frame_state &frame = game.ui->frame();
    core::map_editor_state &editor = game.map_editor;
    data::map *map_data = editor::current_map(game);
    data::scene *item = editor::current_scene(game);

    if (map_data == nullptr || item == nullptr) {
        frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);
        core::set_screen(game, core::screen::MapEdit);
        return;
    }

    if (!game.scene_view) {
        game.scene_view = std::make_unique<scene_state>();
    }

    scene_state &view = *game.scene_view;
    const scene_layout layout = measure_layout(frame);

    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    sync_scene_switch(game, frame, view, editor, *item);

    view.preview_fade.target = view.preview_ready ? 1.0f : 0.0f;
    advance_fade(frame, view.preview_fade);

    view.adjacent_modal.target = editor.adjacent_add_open ? 1.0f : 0.0f;
    advance_fade(frame, view.adjacent_modal);

    const bool blocking =
        editor.adjacent_add_open || view.adjacent_modal.current > 0.0f;

    handle_scene_escape(game, frame, editor, view, blocking);

    if (blocking) {
        view.adjacent = {};
    }

    std::optional<input_block> guard;

    if (blocking) {
        guard.emplace(frame);
    }

    if (page_header(frame, tr(engine::i18n::key::sceneEdit))) {
        view.adjacent = {};
        view.music_open = false;
        editor.adjacent_add_open = false;
        editor.adjacent_add_index = 0;
        core::set_screen(game, core::screen::MapEdit);
    }

    frame.draw->fill_rounded(
        layout.panel, engine::ui::theme::panel,
        engine::ui::uniform_corners(engine::ui::theme::panel_radius));

    frame.draw->stroke(
        layout.panel, engine::ui::theme::border,
        engine::ui::uniform_corners(engine::ui::theme::panel_radius),
        engine::ui::theme::stroke);

    std::optional<input_block> outside;

    if (!layout.panel.contains(frame.mouse)) {
        outside.emplace(frame);
    }

    const float name_top = row_gap;

    const float image_section_top =
        name_top + engine::ui::row_height + section_gap;

    const float preview_top =
        image_section_top + section_height + std::max(section_after, row_gap);

    const float preview_box_height =
        preview_height + (engine::ui::theme::stroke * 2.0f);

    const float import_top = preview_top + preview_box_height + row_gap;

    const float position_section_top = import_top + import_height + section_gap;

    const float x_top = position_section_top + section_height +
                        std::max(section_after, row_gap);

    const float y_top = x_top + engine::ui::row_height + row_gap;
    const float z_top = y_top + engine::ui::row_height + row_gap;
    const float yaw_top = z_top + engine::ui::row_height + row_gap;
    const float music_top = yaw_top + engine::ui::row_height + row_gap;

    const float reverb_section_top =
        music_top + engine::ui::row_height + section_gap;

    const float echo_top =
        reverb_section_top + section_height + std::max(section_after, row_gap);

    const float adjacent_section_top =
        echo_top + engine::ui::row_height + section_gap;

    const float content_full = layout.content_w;

    const float initial_height =
        adjacent_section_top +
        adjacent_panel_height(frame, *item, content_full) +
        (panel_padding * 2.0f);

    // The rows clear the scrollbar gutter only while the bar actually exists,
    // so a list that fits keeps its full width instead of a dead right band.
    const float gutter = engine::ui::widget_detail::scroll_gutter_for(
        layout.scroll, initial_height);

    const float content_w = content_full - gutter;

    const float content_height =
        adjacent_section_top + adjacent_panel_height(frame, *item, content_w) +
        (panel_padding * 2.0f);

    if (view.adjacent.dragging && view.adjacent.touch_drag) {
        frame.touch.panning = false;
        frame.touch.pan_delta = {};
    }

    const float offset = engine::ui::scroll_area(
        frame, widget_key("scene-scroll"), layout.scroll, content_height);

    const rect area{
        .x = layout.content_x,
        .y = 0.0f,
        .w = content_w,
        .h = 0.0f,
    };

    const float origin = layout.content_top - offset;

    const row_boxes name_row = split_row(area, origin + name_top);

    field_label(frame, name_row.label, tr(engine::i18n::key::sceneName), 1.0f,
                field_caption_shift);

    const engine::ui::text_input_result name_result =
        text_field(frame, widget_key("scene-name"), name_row.control,
                   game.field_texts, view.name);

    if (name_result.changed) {
        const std::string name = buffer_text(view.name);

        if (name != item->name) {
            item->name = name;
            std::ignore = game.data->map_save(*map_data);
        }
    }

    section_title(frame, area, origin + image_section_top,
                  tr(engine::i18n::key::sceneImage));

    const float preview_w = std::min(preview_width, content_w);

    const float preview_h = preview_w * (preview_height / preview_width);

    const rect preview_box{
        .x = layout.content_x,
        .y = origin + preview_top,
        .w = preview_w + (engine::ui::theme::stroke * 2.0f),
        .h = preview_h + (engine::ui::theme::stroke * 2.0f),
    };

    draw_preview(game, frame, view, preview_box, *item);

    const rect import_box{
        .x = layout.content_x,
        .y = origin + import_top,
        .w = preview_w,
        .h = import_height,
    };

    if (engine::ui::button(frame, widget_key("scene-import"), import_box,
                           tr(engine::i18n::key::importImage))) {
        core::open_dialog(game, core::dialog_kind::SceneImage,
                          engine::i18n::key::filterImages, "jpg;jpeg;png;webp");
    }

    section_title(frame, area, origin + position_section_top,
                  tr(engine::i18n::key::scenePosition));

    const bool position_valid =
        editor::parse_finite_float(view.x.data()).has_value() &&
        editor::parse_finite_float(view.y.data()).has_value() &&
        editor::parse_finite_float(view.z.data()).has_value() &&
        editor::parse_finite_float(view.yaw.data()).has_value();

    if (!position_valid) {
        label(frame,
              {
                  .x = area.x,
                  .y = origin + position_section_top,
                  .w = area.w,
                  .h = section_height,
              },
              tr(engine::i18n::key::scenePositionInvalid), 16,
              engine::ui::theme::error, text_align::Right);
    }

    const row_boxes x_row = split_row(area, origin + x_top);

    field_label(frame, x_row.label, tr(engine::i18n::key::scenePositionX), 1.0f,
                field_caption_shift);

    const engine::ui::text_input_result x_result = text_field(
        frame, widget_key("scene-x"), x_row.control, game.field_texts, view.x);

    const row_boxes y_row = split_row(area, origin + y_top);

    field_label(frame, y_row.label, tr(engine::i18n::key::scenePositionY), 1.0f,
                field_caption_shift);

    const engine::ui::text_input_result y_result = text_field(
        frame, widget_key("scene-y"), y_row.control, game.field_texts, view.y);

    const row_boxes z_row = split_row(area, origin + z_top);

    field_label(frame, z_row.label, tr(engine::i18n::key::scenePositionZ), 1.0f,
                field_caption_shift);

    const engine::ui::text_input_result z_result = text_field(
        frame, widget_key("scene-z"), z_row.control, game.field_texts, view.z);

    const row_boxes yaw_row = split_row(area, origin + yaw_top);

    field_label(frame, yaw_row.label, tr(engine::i18n::key::sceneFacing), 1.0f,
                field_caption_shift);

    const engine::ui::text_input_result yaw_result =
        text_field(frame, widget_key("scene-yaw"), yaw_row.control,
                   game.field_texts, view.yaw);

    if (x_result.changed) {
        apply_position(game, *map_data, *item, 0, view.x.data());
    }

    if (y_result.changed) {
        apply_position(game, *map_data, *item, 1, view.y.data());
    }

    if (z_result.changed) {
        apply_position(game, *map_data, *item, 2, view.z.data());
    }

    if (yaw_result.changed) {
        apply_yaw(game, *map_data, *item, view.yaw.data());
    }

    {
        panel_block covered(frame);

        draw_music_row(game, frame, view, *map_data, *item, area,
                       origin + music_top, covered);

        section_title(frame, area, origin + reverb_section_top,
                      tr(engine::i18n::key::sceneSoundReverb));

        draw_echo_row(game, frame, *map_data, *item, area, origin + echo_top);

        draw_adjacent_panel(game, frame, view, *map_data, *item, area,
                            origin + adjacent_section_top);
    }

    engine::ui::scroll_area_end(
        frame, widget_key("scene-scroll"), layout.scroll,
        {.content_height = content_height, .offset = offset});

    outside.reset();
    guard.reset();

    if (view.adjacent_modal.current > 0.0f) {
        draw_adjacent_modal(game, frame, view);
    }
}
} // namespace manotete::game::ui
