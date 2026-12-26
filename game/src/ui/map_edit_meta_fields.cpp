#include "manotete/game/ui/map_edit_meta_fields.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::rgb;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float thumb_size = 160.0F;
constexpr int thumb_image_radius = 9;

constexpr float meta_name_top = row_gap;

constexpr float meta_thumb_row_top =
    meta_name_top + engine::ui::row_height + row_gap;

/// The background block hangs a caption band and a fixed number of text lines
/// at the end of the rows, under the spawn point row or the no-scenes hint; the
/// box height only exists once the text engine has baked its line height, so
/// the block's top is computed at draw time.
constexpr int meta_background_lines = 7;

constexpr float meta_thumb_top =
    meta_thumb_row_top + engine::ui::row_height + row_gap;

constexpr float meta_music_top =
    meta_thumb_top + thumb_size + (engine::ui::theme::stroke * 2.0F) + row_gap;

constexpr float meta_spawn_top =
    meta_music_top + engine::ui::row_height + row_gap;

constexpr float meta_empty_gap = 8.0F;
} // namespace

void map_edit_meta_fields::commit_map_name(core::game &game, map_state &view,
                                           data::map &map_data) {
    (void)game.screens_ui().commit_rename_field({
        .buffer = view.name,
        .inline_message = game.map_editor().message,
        .stored = map_data.name,
        .stored_name = map_data.name,
        .stored_id = map_data.id,
        .title_key = engine::i18n::key::mapEdit,
        .rename =
            [&game](std::string_view value) {
                return data::store::map_rename(
                    *game.data(), game.map_editor().map_index, value);
            },
        .succeeded =
            [&game, &view, &map_data](std::string_view old_id) {
                if (old_id != map_data.id) {
                    const std::string previous(old_id);

                    const auto remembered =
                        game.map_editor().floor_memory.find(previous);

                    if (remembered != game.map_editor().floor_memory.end()) {
                        const float floor = remembered->second;
                        game.map_editor().floor_memory.erase(remembered);
                        game.map_editor().floor_memory[map_data.id] = floor;
                    }
                }

                store_text(view.name, map_data.name);
            },
    });
}

void map_edit_meta_fields::commit_map_background(core::game &game,
                                                 map_state &view,
                                                 data::map &map_data) {
    const std::string value = buffer_text(view.background);

    view.background_edited = false;

    if (value == map_data.background) {
        return;
    }

    map_data.background = value;
    view.background_sync = value;
    std::ignore = game.data()->map_save(map_data);
}

meta_heights map_edit_meta_fields::measure_meta(frame &frame,
                                                const data::map &map_data,
                                                std::string_view message,
                                                const rect &area,
                                                float muted_height) {
    // The box wraps `meta_background_lines` lines of the body font, so its
    // height depends on the line height the current font bakes.
    text_style background_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text,
        text_align::Left);

    background_style.wrap = true;

    const float background_box_height =
        (static_cast<float>(meta_background_lines) *
         frame.surfaces().text().line_height(background_style)) +
        (static_cast<float>(meta_background_lines - 1) *
         background_style.line_gap) +
        (2.0F * engine::ui::text_box_padding_y);

    float background_top = meta_spawn_top + engine::ui::row_height + row_gap;

    if (map_data.scenes.empty()) {
        background_top = meta_music_top + engine::ui::row_height +
                         meta_empty_gap + muted_height + row_gap;
    }

    float content_height =
        background_top + engine::ui::row_height + background_box_height;

    text_style message_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::secondary);

    message_style.wrap = true;

    const float message_height = message.empty()
                                     ? 0.0F
                                     : frame.surfaces().text().measure_height(
                                           message, message_style, area.w);

    const float message_top = content_height + row_gap;

    if (!message.empty()) {
        content_height += row_gap + message_height;
    }

    return {
        .background_box_height = background_box_height,
        .background_top = background_top,
        .content_height = content_height,
        .message_top = message_top,
        .message_height = message_height,
    };
}

void map_edit_meta_fields::draw_name_field(core::game &game, frame &frame,
                                           map_state &view, data::map &map_data,
                                           const rect &area, float top) {
    const row_boxes name_row = split_row(area, top + meta_name_top);

    screen_helpers::field_label(frame, name_row.label,
                                engine::i18n::tr(engine::i18n::key::mapName),
                                1.0F, field_caption_shift);

    const engine::ui::text_input_result name_result =
        screen_helpers::text_field(frame, widget_key("map-name"),
                                   name_row.control, game.field_texts(),
                                   view.name);

    if (name_result.submitted) {
        frame.consume_key(SDLK_RETURN);
        frame.consume_key(SDLK_KP_ENTER);
    }

    if (name_result.submitted || !name_result.focused) {
        map_edit_meta_fields::commit_map_name(game, view, map_data);
    }
}

void map_edit_meta_fields::draw_thumb_block(core::game &game, frame &frame,
                                            map_state &view,
                                            data::map &map_data,
                                            const rect &area, float top,
                                            bool assets_ready) {
    const row_boxes thumb_row = split_row(area, top + meta_thumb_row_top);

    screen_helpers::field_label(
        frame, thumb_row.label,
        engine::i18n::tr(engine::i18n::key::mapThumbnail));

    const std::string_view upload =
        engine::i18n::tr(engine::i18n::key::mapUploadThumbnail);

    const float upload_width = button_width(frame, upload);

    if (frame.buttons().button(widget_key("map-thumb-upload"),
                               {
                                   .x = thumb_row.control.x,
                                   .y = thumb_row.control.y,
                                   .w = upload_width,
                                   .h = engine::ui::row_height,
                               },
                               upload)) {
        game.open_dialog(core::dialog_kind::MapThumbnail,
                         engine::i18n::key::filterImages, "jpg;jpeg;png;webp");
    }

    const rect thumb{
        .x = area.x,
        .y = top + meta_thumb_top,
        .w = thumb_size + (engine::ui::theme::stroke * 2.0F),
        .h = thumb_size + (engine::ui::theme::stroke * 2.0F),
    };

    frame.surfaces().draw().fill_rounded(
        thumb, engine::ui::theme::surface,
        engine::ui::uniform_corners(engine::ui::theme::card_radius));

    frame.surfaces().draw().stroke(
        thumb, engine::ui::theme::border,
        engine::ui::uniform_corners(engine::ui::theme::card_radius),
        engine::ui::theme::stroke);

    if (!assets_ready) {
        screen_helpers::label(frame, thumb.inset(engine::ui::theme::stroke),
                              engine::i18n::tr(engine::i18n::key::loadingTitle),
                              engine::ui::theme::body_size,
                              engine::ui::theme::secondary, text_align::Center);

        return;
    }

    engine::ui::image_style photo;
    photo.tint = rgb(0xFFFFFF).scaled_alpha(view.canvas_fade.current);

    photo.radius =
        engine::ui::uniform_corners(static_cast<float>(thumb_image_radius));

    photo.cover = true;

    screen_helpers::draw_image(frame,
                               game.screens_ui().load_image(map_data.thumbnail),
                               thumb.inset(engine::ui::theme::stroke), photo);
}

void map_edit_meta_fields::draw_music_block(frame &frame,
                                            core::map_editor_state &editor,
                                            const rect &area, float top) {
    const row_boxes music_row = split_row(area, top + meta_music_top);

    screen_helpers::field_label(frame, music_row.label,
                                engine::i18n::tr(engine::i18n::key::mapMusic));

    const std::string_view manage =
        engine::i18n::tr(engine::i18n::key::mapManageMusic);

    const float manage_width = button_width(frame, manage);

    if (frame.buttons().button(
            widget_key("map-music-manage"),
            {
                .x = music_row.control.right() - manage_width,
                .y = music_row.control.y,
                .w = manage_width,
                .h = engine::ui::row_height,
            },
            manage)) {
        editor.music_modal_open = true;
    }
}

void map_edit_meta_fields::draw_spawn_block(
    core::game &game, frame &frame, map_state &view, data::map &map_data,
    panel_block &covered, const rect &area, float top, float muted_height) {
    if (map_data.scenes.empty()) {
        screen_helpers::label(frame,
                              {
                                  .x = area.x,
                                  .y = top + meta_music_top +
                                       engine::ui::row_height + meta_empty_gap,
                                  .w = area.w,
                                  .h = muted_height,
                              },
                              engine::i18n::tr(engine::i18n::key::mapNoScenes),
                              engine::ui::theme::body_size,
                              engine::ui::theme::secondary, text_align::Left);

        return;
    }

    const row_boxes spawn_row = split_row(area, top + meta_spawn_top);

    screen_helpers::field_label(
        frame, spawn_row.label,
        engine::i18n::tr(engine::i18n::key::mapSpawnPoint), 1.0F,
        field_caption_shift);

    const int scene_count = static_cast<int>(map_data.scenes.size());
    int selected = map_data.spawn_scene.value_or(0);

    if (scene_count > 0) {
        selected = std::clamp(selected, 0, scene_count - 1);
    } else {
        selected = 0;
    }

    const widget_id spawn_id = widget_key("dd-spawn");

    dropdown_state spawn{.open = view.spawn_open, .selected = selected};

    form_helpers::dropdown_field(
        frame, spawn_id, spawn_row.control,
        [&map_data] {
            std::vector<std::string> options;
            options.reserve(map_data.scenes.size());

            std::ranges::transform(
                map_data.scenes, std::back_inserter(options),
                [](const data::scene &item) { return item.name; });

            return std::make_shared<const std::vector<std::string>>(
                std::move(options));
        },
        spawn,
        [&game, &map_data](int picked) {
            map_data.spawn_scene = picked;
            std::ignore = game.data()->map_save(map_data);
        },
        &covered,
        {
            .shown = [&map_data](int index) -> std::string_view {
                return map_data.scenes.at(static_cast<std::size_t>(index)).name;
            },
            .before_panel = {},
            .enabled = true,
            .opacity = 1.0F,
        });

    view.spawn_open = spawn.open;
}

void map_edit_meta_fields::draw_background_block(
    core::game &game, frame &frame, map_state &view, data::map &map_data,
    const rect &area, float top, float background_top, float box_height) {
    if (view.background_sync != map_data.background) {
        store_text(view.background, map_data.background);

        view.background_sync = map_data.background;
        view.background_edited = false;
        view.background_edit_text.assign(view.background.data());
    }

    screen_helpers::field_label(
        frame,
        {
            .x = area.x,
            .y = top + background_top,
            .w = area.w,
            .h = engine::ui::row_height,
        },
        engine::i18n::tr(engine::i18n::key::mapBackground));

    const rect background_box{
        .x = area.x,
        .y = top + background_top + engine::ui::row_height,
        .w = area.w,
        .h = box_height,
    };

    std::string &background_value = view.background_edit_text;

    const engine::ui::text_input_result background_result =
        frame.text_areas().text_area(widget_key("map-background"),
                                     background_box, background_value,
                                     view.background.size() - 1);

    if (background_result.changed) {
        store_text(view.background, background_value);
        view.background_edited = true;
    }

    if (view.background_edited && !background_result.focused) {
        map_edit_meta_fields::commit_map_background(game, view, map_data);
    }
}
} // namespace manotete::game::ui::detail
