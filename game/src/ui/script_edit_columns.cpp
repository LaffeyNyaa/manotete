#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_cast.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"
#include "manotete/game/ui/script_edit_text_area.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
struct script_edit_columns_local {
    static float left_content_height(core::game &game);
    static int music_selected(core::game &game, const data::script_line *line);
    static int scene_selected(core::game &game);

    static int speaker_selected(core::game &game,
                                const data::script_line *line);

    static void draw_music_row(core::game &game, frame &frame, const rect &view,
                               script_state &state,
                               const data::script_line *line,
                               const rect &content, float y,
                               const text_style &label_style, float alpha);

    static void draw_scene_row(core::game &game, frame &frame, const rect &view,
                               script_state &state, const rect &content,
                               float y, const text_style &label_style,
                               float alpha);

    static void draw_speaker_row(core::game &game, frame &frame,
                                 const rect &view, script_state &state,
                                 const data::script_line *line,
                                 const rect &content, float y,
                                 const text_style &label_style, float alpha);

    static void draw_dialogue_text_row(core::game &game, frame &frame,
                                       script_state &state,
                                       data::script_line *line, float alpha,
                                       const rect &content, float &y);

    static void draw_props(core::game &game, frame &frame, const rect &view,
                           script_state &state, float alpha,
                           const rect &content, float &y);

    static std::shared_ptr<const std::vector<std::string>>
    cached_music_options(script_state &view, core::game &game);

    static std::shared_ptr<const std::vector<std::string>>
    cached_scene_options(script_state &view, core::game &game);

    static std::shared_ptr<const std::vector<std::string>>
    cached_speaker_options(script_state &view, core::game &game);
};
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui::script_edit {
namespace {
using engine::ui::make_text_style;
using engine::ui::row_height;
using engine::ui::text_style;
using engine::ui::widget_key;
using engine::ui::widget_detail::scroll_content_width;

constexpr float prop_row_gap = 6.0F;
constexpr float prop_rows = 3.0F;
constexpr float props_margin_top = 6.0F;
constexpr float props_margin_bottom = 8.0F;
constexpr float text_label_height = 22.0F;
constexpr float text_label_gap = 5.0F;
constexpr float text_area_height = 96.0F;

float script_edit_columns_local::left_content_height(core::game &game) {
    const data::script_line *line = game.script_ui().selected_line();
    const std::size_t actors = line == nullptr ? 0 : line->actors.size();

    return props_margin_top + (prop_rows * row_height) +
           ((prop_rows - 1.0F) * prop_row_gap) + props_margin_bottom +
           text_label_height + text_label_gap + text_area_height +
           props_margin_bottom + section_margin_top + section_line_height +
           section_margin_bottom +
           (static_cast<float>(actors) * actor_card_band_height());
}

/// The music labels of the script's bound map, shared with the popup and
/// rebuilt only when the map or the language changes.
/// @param view View state read and updated for this frame.
/// @param game Game services supplying state, settings and engine handles.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::shared_ptr<const std::vector<std::string>>
script_edit_columns_local::cached_music_options(script_state &view,
                                                core::game &game) {
    const data::map *map = game.script_ui().bound_map();

    std::uint64_t key = engine::core::fnv1a(engine::i18n::locale::language());

    key = engine::core::fnv1a(
        engine::i18n::tr(engine::i18n::key::scriptMusicNone), key);

    if (map != nullptr) {
        key = engine::core::fnv1a(map->id, key);

        key = std::accumulate(
            map->musics.begin(), map->musics.end(), key,
            [](std::uint64_t value, const data::music_track &track) {
                return engine::core::fnv1a(
                    track.name, engine::core::fnv1a(track.id, value));
            });
    }

    if (view.music_options == nullptr || view.music_options_key != key) {
        std::vector<std::string> options;

        options.reserve(map == nullptr ? 1 : map->musics.size() + 1);

        options.emplace_back(
            engine::i18n::tr(engine::i18n::key::scriptMusicNone));

        if (map != nullptr) {
            std::ranges::transform(
                map->musics, std::back_inserter(options),
                [](const data::music_track &track) { return track.name; });
        }

        view.music_options = std::make_shared<const std::vector<std::string>>(
            std::move(options));

        view.music_options_key = key;
    }

    return view.music_options;
}

int script_edit_columns_local::music_selected(core::game &game,
                                              const data::script_line *line) {
    if (line == nullptr) {
        return 0;
    }

    const data::map *map = game.script_ui().bound_map();

    if (map == nullptr) {
        return 0;
    }

    const std::optional<std::size_t> index = map->music_index(line->music_id);

    return index.has_value() ? static_cast<int>(*index) + 1 : 0;
}

/// The scene labels of the script's bound map, shared with the popup and
/// rebuilt only when the map or the language changes.
/// @param view View state read and updated for this frame.
/// @param game Game services supplying state, settings and engine handles.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::shared_ptr<const std::vector<std::string>>
script_edit_columns_local::cached_scene_options(script_state &view,
                                                core::game &game) {
    const data::map *map = game.script_ui().bound_map();

    std::uint64_t key = engine::core::fnv1a(engine::i18n::locale::language());

    key = engine::core::fnv1a(
        engine::i18n::tr(engine::i18n::key::scriptSceneEmpty), key);

    if (map != nullptr) {
        key = engine::core::fnv1a(map->id, key);

        key =
            std::accumulate(map->scenes.begin(), map->scenes.end(), key,
                            [](std::uint64_t value, const data::scene &entry) {
                                return engine::core::fnv1a(entry.name, value);
                            });
    }

    if (view.scene_options == nullptr || view.scene_options_key != key) {
        std::vector<std::string> options;

        if (map == nullptr || map->scenes.empty()) {
            options.emplace_back(
                engine::i18n::tr(engine::i18n::key::scriptSceneEmpty));
        } else {
            options.reserve(map->scenes.size());

            std::ranges::transform(
                map->scenes, std::back_inserter(options),
                [](const data::scene &entry) { return entry.name; });
        }

        view.scene_options = std::make_shared<const std::vector<std::string>>(
            std::move(options));

        view.scene_options_key = key;
    }

    return view.scene_options;
}

int script_edit_columns_local::scene_selected(core::game &game) {
    const data::script_scene_entry *scene = game.script_ui().selected_scene();
    const data::map *map = game.script_ui().bound_map();

    if (scene == nullptr || map == nullptr || !scene->map_scene.has_value() ||
        static_cast<std::size_t>(*scene->map_scene) >= map->scenes.size()) {
        return 0;
    }

    return *scene->map_scene;
}

/// The character labels of the speaker dropdown, shared with its popup and
/// rebuilt only when the merged cast or the language changes.
/// @param view View state read and updated for this frame.
/// @param game Game services supplying state, settings and engine handles.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::shared_ptr<const std::vector<std::string>>
script_edit_columns_local::cached_speaker_options(script_state &view,
                                                  core::game &game) {
    const std::vector<script_cast::character_choice> choices =
        game.script_ui().character_choices();

    const std::string_view first =
        engine::i18n::tr(engine::i18n::key::scriptNone);

    const std::uint64_t key = character_list_key(first, choices);

    if (view.speaker_options == nullptr || view.speaker_options_key != key) {
        view.speaker_options = std::make_shared<const std::vector<std::string>>(
            character_list_options(first, choices));

        view.speaker_options_key = key;
    }

    return view.speaker_options;
}

int script_edit_columns_local::speaker_selected(core::game &game,
                                                const data::script_line *line) {
    if (line == nullptr || line->speaker.empty()) {
        return 0;
    }

    const std::vector<script_cast::character_choice> choices =
        game.script_ui().character_choices();

    const auto found = std::ranges::find_if(
        choices, [line](const script_cast::character_choice &choice) {
            return choice.id == line->speaker;
        });

    if (found == std::ranges::end(choices)) {
        return 0;
    }

    return static_cast<int>(found - choices.begin()) + 1;
}

/// The label and dropdown boxes of one props row.
struct props_row {
    rect label;
    rect box;
};

props_row props_row_boxes(const rect &content, float y) {
    const float dropdown_x = content.x + 64.0F;

    return {
        .label = {.x = content.x, .y = y, .w = label_column, .h = row_height},
        .box =
            {
                .x = dropdown_x,
                .y = y,
                .w = content.right() - dropdown_x,
                .h = row_height,
            },
    };
}

/// The scene music row; picking a track also plays it so the editor previews
/// the scene the way the stage would.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view Read-only view state consulted for this frame.
/// @param state Mutable state updated during the call.
/// @param line Zero-based line index.
/// @param content Inner content rectangle, excluding panel padding.
/// @param y Vertical cursor in logical pixels, advanced by the call.
/// @param label_style Read-only text_style borrowed for the call.
/// @param alpha Clamped alpha in 0 to 1.
/// @throws std::bad_alloc when allocating state or buffers.
void script_edit_columns_local::draw_music_row(
    core::game &game, frame &frame, const rect &view, script_state &state,
    const data::script_line *line, const rect &content, float y,
    const text_style &label_style, float alpha) {
    const props_row row = props_row_boxes(content, y);

    frame.surfaces().text().draw(
        frame.surfaces().draw(),
        engine::i18n::tr(engine::i18n::key::scriptMusicLabel), row.label,
        label_style);

    close_scrolled_dropdown({.view = view, .value_box = row.box},
                            state.music_open);

    const bool was = state.music_open;

    script_edit::script_edit_chrome_helpers::chrome_dropdown(
        frame, widget_key("script-music"), row.box,
        script_edit_columns_local::cached_music_options(state, game),
        script_edit_columns_local::music_selected(game, line), state.music_open,
        alpha,
        [&game, &state](int index) {
            data::script_line *current = game.script_ui().selected_line();
            const data::map *map = game.script_ui().bound_map();

            if (current == nullptr || map == nullptr) {
                return;
            }

            current->music_id =
                index <= 0 ||
                        static_cast<std::size_t>(index) > map->musics.size()
                    ? std::string()
                    : map->musics.at(static_cast<std::size_t>(index) - 1).id;

            game.script_ui().save_script();
            game.script_ui().play_line_music(state, map, current);
        },
        true, true,
        {
            .pad_left = 10.0F,
            .pad_right = 26.0F,
            .arrow_right = arrow_margin_tight,
        },
        &state.dropdown_area);

    if (!was && state.music_open) {
        script_edit::script_edit_panels_helpers::close_dropdowns(
            state, &state.music_open);
    }
}

/// The map scene the line's scene entry points at; disabled while the bound map
/// has no scenes.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view Read-only view state consulted for this frame.
/// @param state Mutable state updated during the call.
/// @param content Inner content rectangle, excluding panel padding.
/// @param y Vertical cursor in logical pixels, advanced by the call.
/// @param label_style Read-only text_style borrowed for the call.
/// @param alpha Clamped alpha in 0 to 1.
/// @throws std::exception when a called operation fails or allocates.
void script_edit_columns_local::draw_scene_row(
    core::game &game, frame &frame, const rect &view, script_state &state,
    const rect &content, float y, const text_style &label_style, float alpha) {
    const props_row row = props_row_boxes(content, y);

    frame.surfaces().text().draw(
        frame.surfaces().draw(),
        engine::i18n::tr(engine::i18n::key::scriptSceneLabel), row.label,
        label_style);

    close_scrolled_dropdown({.view = view, .value_box = row.box},
                            state.scene_open);

    const bool was = state.scene_open;

    const data::map *map = game.script_ui().bound_map();
    const bool scene_pickable = map != nullptr && !map->scenes.empty();

    script_edit::script_edit_chrome_helpers::chrome_dropdown(
        frame, widget_key("script-scene"), row.box,
        script_edit_columns_local::cached_scene_options(state, game),
        script_edit_columns_local::scene_selected(game), state.scene_open,
        alpha,
        [&game](int index) {
            data::script_scene_entry *entry = game.script_ui().selected_scene();

            if (entry == nullptr) {
                return;
            }

            entry->map_scene = index;

            game.script_ui().save_script();
        },
        scene_pickable, true,
        {
            .pad_left = 10.0F,
            .pad_right = 26.0F,
            .arrow_right = arrow_margin_tight,
        },
        &state.dropdown_area);

    if (!was && state.scene_open) {
        script_edit::script_edit_panels_helpers::close_dropdowns(
            state, &state.scene_open);
    }
}

void script_edit_columns_local::draw_speaker_row(
    core::game &game, frame &frame, const rect &view, script_state &state,
    const data::script_line *line, const rect &content, float y,
    const text_style &label_style, float alpha) {
    const props_row row = props_row_boxes(content, y);

    frame.surfaces().text().draw(
        frame.surfaces().draw(),
        engine::i18n::tr(engine::i18n::key::scriptSpeakerLabel), row.label,
        label_style);

    close_scrolled_dropdown({.view = view, .value_box = row.box},
                            state.speaker_open);

    const bool was = state.speaker_open;

    script_edit::script_edit_chrome_helpers::chrome_dropdown(
        frame, widget_key("script-speaker"), row.box,
        script_edit_columns_local::cached_speaker_options(state, game),
        script_edit_columns_local::speaker_selected(game, line),
        state.speaker_open, alpha,
        [&game](int index) {
            data::script_line *current = game.script_ui().selected_line();

            if (current == nullptr) {
                return;
            }

            const std::vector<script_cast::character_choice> choices =
                game.script_ui().character_choices();

            current->speaker =
                index <= 0 || static_cast<std::size_t>(index) > choices.size()
                    ? std::string()
                    : choices.at(static_cast<std::size_t>(index) - 1).id;

            game.script_ui().save_script();
        },
        true, true,
        {
            .pad_left = 10.0F,
            .pad_right = 26.0F,
            .arrow_right = arrow_margin_tight,
        },
        &state.dropdown_area);

    if (!was && state.speaker_open) {
        script_edit::script_edit_panels_helpers::close_dropdowns(
            state, &state.speaker_open);
    }
}

/// The dialogue text caption and its editor, the last row of the props block;
/// the editor is disabled while a preview owns the text.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
/// @param line Zero-based line index.
/// @param alpha Clamped alpha in 0 to 1.
/// @param content Inner content rectangle, excluding panel padding.
/// @param y Vertical cursor in logical pixels, advanced by the call.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void script_edit_columns_local::draw_dialogue_text_row(
    core::game &game, frame &frame, script_state &state,
    data::script_line *line, float alpha, const rect &content, float &y) {
    frame.surfaces().text().draw(
        frame.surfaces().draw(),
        engine::i18n::tr(engine::i18n::key::scriptDialogueText),
        {.x = content.x, .y = y, .w = content.w, .h = text_label_height},
        make_text_style(engine::ui::theme::small_size,
                        engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, text_label_height));

    y += text_label_height + text_label_gap;

    const rect area{
        .x = content.x,
        .y = y,
        .w = content.w,
        .h = text_area_height,
    };

    const bool enabled = line != nullptr && !state.preview_active;

    if (script_edit::script_edit_text_area_helpers::chrome_text_area(
            frame, widget_key("script-line-text"), area, state, enabled,
            alpha) &&
        line != nullptr) {
        line->text = state.line_text;
        game.script_ui().save_script();
    }

    y += text_area_height + props_margin_bottom;
}

void script_edit_columns_local::draw_props(core::game &game, frame &frame,
                                           const rect &view,
                                           script_state &state, float alpha,
                                           const rect &content, float &y) {
    data::script_line *line = game.script_ui().selected_line();

    const text_style label_style =
        make_text_style(engine::ui::theme::small_size,
                        engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, row_height);

    script_edit_columns_local::draw_music_row(game, frame, view, state, line,
                                              content, y, label_style, alpha);

    y += row_height + prop_row_gap;

    script_edit_columns_local::draw_scene_row(game, frame, view, state, content,
                                              y, label_style, alpha);

    y += row_height + prop_row_gap;

    script_edit_columns_local::draw_speaker_row(game, frame, view, state, line,
                                                content, y, label_style, alpha);

    y += row_height + props_margin_bottom;

    script_edit_columns_local::draw_dialogue_text_row(game, frame, state, line,
                                                      alpha, content, y);
}
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void script_editor_host::draw_left_column(frame &frame, script_state &state,
                                          float alpha) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    const rect panel = editor_left_column(frame);

    frame.surfaces().panel_surface(
        panel,
        {
            .face = engine::ui::theme::panel.with_alpha(0xF0),
            .line = engine::ui::theme::border,
        },
        alpha);

    const rect view = panel.inset(engine::ui::theme::stroke);

    const float reserved = add_actor_band_height();

    const rect scroll_view{
        .x = view.x,
        .y = view.y,
        .w = view.w,
        .h = std::max(0.0F, view.h - reserved),
    };

    const float height =
        panel_padding_y + script_edit_columns_local::left_content_height(game);

    const float inner_width =
        scroll_content_width(scroll_view, height) - (panel_padding_x * 2.0F);

    const rect content{
        .x = scroll_view.x + panel_padding_x,
        .y = scroll_view.y + panel_padding_y,
        .w = std::max(0.0F, inner_width),
        .h = 0.0F,
    };

    const float offset = frame.scrolling().scroll_area(
        widget_key(left_scroll_name), scroll_view, height);

    float y = scroll_view.y + panel_padding_y - offset + props_margin_top;

    script_edit_columns_local::draw_props(game, frame, scroll_view, state,
                                          alpha, content, y);

    game.script_ui().draw_actors(frame, scroll_view, state, alpha, content, y);

    frame.scrolling().scroll_area_end(
        widget_key(left_scroll_name), scroll_view,
        {.content_height = height, .offset = offset}, alpha);

    game.script_ui().draw_add_actor(
        frame, state, alpha,
        {.x = content.x, .width = content.w, .bottom = view.bottom()});
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {
} // namespace manotete::game::ui::script_edit
