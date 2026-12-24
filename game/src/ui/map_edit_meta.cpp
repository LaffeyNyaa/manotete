#include "manotete/game/ui/map_edit_meta.h"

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
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
namespace {
struct meta_heights;

struct map_edit_meta_local {

    static void commit_map_name(core::game &game, map_state &view,
                                data::map &map_data);

    static void commit_map_background(core::game &game, map_state &view,
                                      data::map &map_data);

    static void draw_name_field(core::game &game, frame &frame, map_state &view,
                                data::map &map_data, const rect &area,
                                float top);

    static void draw_thumb_block(core::game &game, frame &frame,
                                 map_state &view, data::map &map_data,
                                 const rect &area, float top,
                                 bool assets_ready);

    static void draw_spawn_block(core::game &game, frame &frame,
                                 map_state &view, data::map &map_data,
                                 panel_block &covered, const rect &area,
                                 float top, float muted_height);

    static void draw_background_block(core::game &game, frame &frame,
                                      map_state &view, data::map &map_data,
                                      const rect &area, float top,
                                      float background_top, float box_height);

    static meta_heights measure_meta(frame &frame, const data::map &map_data,
                                     std::string_view message, const rect &area,
                                     float muted_height);

    static void draw_music_block(frame &frame, core::map_editor_state &editor,
                                 const rect &area, float top);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::i18n::tr;
using engine::ui::corners;
using engine::ui::frame;
using engine::ui::rect;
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

/// Commits the name field once it loses focus or its edit is submitted; the
/// rename moves the folder and follows into every reference, or changes
/// nothing, puts the stored name back and reports why in the error dialog.
/// @param game Game services supplying state, settings and engine handles.
/// @param view View state read and updated for this frame.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @throws std::bad_alloc when allocating state or buffers.
void map_edit_meta_local::commit_map_name(core::game &game, map_state &view,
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

/// Commits the background field once it loses focus; the text is free-form, so
/// it stores verbatim and rewrites the map's JSON without the rename cascade.
/// @param game Game services supplying state, settings and engine handles.
/// @param view View state read and updated for this frame.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @throws std::bad_alloc when allocating state or buffers.
void map_edit_meta_local::commit_map_background(core::game &game,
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

/// The heights the column lays its rows out from, all measured from the fonts
/// the current bake provides.
struct meta_heights {
    float background_box_height;
    float background_top;
    float content_height;
    float message_top;
    float message_height;
};

meta_heights map_edit_meta_local::measure_meta(frame &frame,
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

/// The name field, which commits on submit or focus loss so a rejected rename
/// snaps back to the stored name.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view View state read and updated for this frame.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @param area Screen rectangle in logical pixels.
/// @param top Top edge in logical pixels.
/// @throws std::exception when a called operation fails or allocates.
void map_edit_meta_local::draw_name_field(core::game &game, frame &frame,
                                          map_state &view, data::map &map_data,
                                          const rect &area, float top) {
    const row_boxes name_row = split_row(area, top + meta_name_top);

    screen_helpers::field_label(frame, name_row.label,
                                tr(engine::i18n::key::mapName), 1.0F,
                                field_caption_shift);

    const engine::ui::text_input_result name_result =
        screen_helpers::text_field(frame, widget_key("map-name"),
                                   name_row.control, game.field_texts(),
                                   view.name);

    if (name_result.submitted) {
        frame.consume_key(SDLK_RETURN);
        frame.consume_key(SDLK_KP_ENTER);
    }

    if (name_result.submitted || !name_result.focused) {
        map_edit_meta_local::commit_map_name(game, view, map_data);
    }
}

/// The thumbnail label, its upload button and the picture box, which holds a
/// loading label until the art is in VRAM.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view View state read and updated for this frame.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @param area Screen rectangle in logical pixels.
/// @param top Top edge in logical pixels.
/// @param assets_ready True to enable assets ready; false to leave it off.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void map_edit_meta_local::draw_thumb_block(core::game &game, frame &frame,
                                           map_state &view, data::map &map_data,
                                           const rect &area, float top,
                                           bool assets_ready) {
    const row_boxes thumb_row = split_row(area, top + meta_thumb_row_top);

    screen_helpers::field_label(frame, thumb_row.label,
                                tr(engine::i18n::key::mapThumbnail));

    const std::string_view upload = tr(engine::i18n::key::mapUploadThumbnail);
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
                              tr(engine::i18n::key::loadingTitle),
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

void map_edit_meta_local::draw_music_block(frame &frame,
                                           core::map_editor_state &editor,
                                           const rect &area, float top) {
    const row_boxes music_row = split_row(area, top + meta_music_top);

    screen_helpers::field_label(frame, music_row.label,
                                tr(engine::i18n::key::mapMusic));

    const std::string_view manage = tr(engine::i18n::key::mapManageMusic);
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

/// The spawn point dropdown, or the hint that a map without scenes has nothing
/// to spawn on.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view View state read and updated for this frame.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @param covered Borrowed panel_block supplied by the caller.
/// @param area Screen rectangle in logical pixels.
/// @param top Top edge in logical pixels.
/// @param muted_height Scalar value in muted height, in the units of the
/// surrounding layout.
/// @throws std::bad_alloc when allocating state or buffers.
void map_edit_meta_local::draw_spawn_block(core::game &game, frame &frame,
                                           map_state &view, data::map &map_data,
                                           panel_block &covered,
                                           const rect &area, float top,
                                           float muted_height) {
    if (map_data.scenes.empty()) {
        screen_helpers::label(frame,
                              {
                                  .x = area.x,
                                  .y = top + meta_music_top +
                                       engine::ui::row_height + meta_empty_gap,
                                  .w = area.w,
                                  .h = muted_height,
                              },
                              tr(engine::i18n::key::mapNoScenes),
                              engine::ui::theme::body_size,
                              engine::ui::theme::secondary, text_align::Left);

        return;
    }

    const row_boxes spawn_row = split_row(area, top + meta_spawn_top);

    screen_helpers::field_label(frame, spawn_row.label,
                                tr(engine::i18n::key::mapSpawnPoint), 1.0F,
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

/// The background prose. The buffer is the field's to lose: it refills only
/// when the stored text changed underneath, and it commits on focus loss like
/// the name field, so typing never rewrites the map's JSON every frame.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view View state read and updated for this frame.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @param area Screen rectangle in logical pixels.
/// @param top Top edge in logical pixels.
/// @param background_top Scalar value in background top, in the units of the
/// surrounding layout.
/// @param box_height Scalar value in box height, in the units of the
/// surrounding layout.
/// @throws std::bad_alloc when allocating state or buffers.
void map_edit_meta_local::draw_background_block(
    core::game &game, frame &frame, map_state &view, data::map &map_data,
    const rect &area, float top, float background_top, float box_height) {
    if (view.background_sync != map_data.background) {
        store_text(view.background, map_data.background);

        view.background_sync = map_data.background;
        view.background_edited = false;
        view.background_edit_text.assign(view.background.data());
    }

    screen_helpers::field_label(frame,
                                {
                                    .x = area.x,
                                    .y = top + background_top,
                                    .w = area.w,
                                    .h = engine::ui::row_height,
                                },
                                tr(engine::i18n::key::mapBackground));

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
        map_edit_meta_local::commit_map_background(game, view, map_data);
    }
}
} // namespace

void ui::editor_host::draw_meta(frame &frame, map_state &view,
                                core::map_editor_state &editor,
                                const map_layout &layout, data::map &map_data,
                                bool assets_ready) const {
    core::game &game = owner();
    const std::string_view message{editor.message.data()};

    const auto muted_height_for = [&](float width) {
        if (!map_data.scenes.empty()) {
            return 0.0F;
        }

        text_style style = engine::ui::make_text_style(
            engine::ui::theme::body_size, engine::ui::theme::secondary);

        style.wrap = true;

        return frame.surfaces().text().measure_height(
            tr(engine::i18n::key::mapNoScenes), style, width);
    };

    // The column reclaims the scrollbar gutter whenever no bar stands in it,
    // and gives it back once the first measurement proves the rows overflow.
    rect area{
        .x = layout.meta_content.x,
        .y = layout.meta_content.y,
        .w = layout.meta_content.w + engine::ui::widget_detail::scroll_gutter,
        .h = layout.meta_content.h,
    };

    float muted_height = muted_height_for(area.w);

    meta_heights heights = map_edit_meta_local::measure_meta(
        frame, map_data, message, area, muted_height);

    if (engine::ui::widget_detail::scrolls(layout.meta_scroll,
                                           heights.content_height)) {
        area.w = layout.meta_content.w;
        muted_height = muted_height_for(area.w);

        heights = map_edit_meta_local::measure_meta(frame, map_data, message,
                                                    area, muted_height);
    }

    frame.surfaces().panel_surface(
        layout.meta, {.face = canvas_face, .line = engine::ui::theme::border});

    const float offset = frame.scrolling().scroll_area(
        widget_key("map-meta"), layout.meta_scroll, heights.content_height);

    const float top = area.y - offset;

    map_edit_meta_local::draw_name_field(game, frame, view, map_data, area,
                                         top);

    map_edit_meta_local::draw_thumb_block(game, frame, view, map_data, area,
                                          top, assets_ready);

    map_edit_meta_local::draw_music_block(frame, editor, area, top);

    panel_block covered(frame);

    map_edit_meta_local::draw_spawn_block(game, frame, view, map_data, covered,
                                          area, top, muted_height);

    map_edit_meta_local::draw_background_block(
        game, frame, view, map_data, area, top, heights.background_top,
        heights.background_box_height);

    const std::string_view shown_message{editor.message.data()};

    if (!shown_message.empty()) {
        text_style message_style = engine::ui::make_text_style(
            engine::ui::theme::body_size, engine::ui::theme::secondary);

        message_style.wrap = true;

        frame.surfaces().text().draw(frame.surfaces().draw(), shown_message,
                                     {
                                         .x = area.x,
                                         .y = top + heights.message_top,
                                         .w = area.w,
                                         .h = heights.message_height,
                                     },
                                     message_style);
    }

    frame.scrolling().scroll_area_end(
        widget_key("map-meta"), layout.meta_scroll,
        {.content_height = heights.content_height, .offset = offset});
}
} // namespace manotete::game::ui
