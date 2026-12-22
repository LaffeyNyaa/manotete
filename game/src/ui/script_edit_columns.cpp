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
#include "manotete/game/core/state.h"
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
#include "manotete/game/ui/state.h"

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

float left_content_height(core::state &game) {
    const data::script_line *line = selected_line(game);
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
std::shared_ptr<const std::vector<std::string>>
cached_music_options(script_state &view, core::state &game) {
    const data::map *map = bound_map(game);

    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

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

int music_selected(core::state &game, const data::script_line *line) {
    if (line == nullptr) {
        return 0;
    }

    const data::map *map = bound_map(game);

    if (map == nullptr) {
        return 0;
    }

    const std::optional<std::size_t> index = map->music_index(line->music_id);

    return index.has_value() ? static_cast<int>(*index) + 1 : 0;
}

/// The scene labels of the script's bound map, shared with the popup and
/// rebuilt only when the map or the language changes.
std::shared_ptr<const std::vector<std::string>>
cached_scene_options(script_state &view, core::state &game) {
    const data::map *map = bound_map(game);

    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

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

int scene_selected(core::state &game) {
    const data::script_scene_entry *scene = selected_scene(game);
    const data::map *map = bound_map(game);

    if (scene == nullptr || map == nullptr || !scene->map_scene.has_value() ||
        static_cast<std::size_t>(*scene->map_scene) >= map->scenes.size()) {
        return 0;
    }

    return *scene->map_scene;
}

/// The character labels of the speaker dropdown, shared with its popup and
/// rebuilt only when the merged cast or the language changes.
std::shared_ptr<const std::vector<std::string>>
cached_speaker_options(script_state &view, core::state &game) {
    const std::vector<script_cast::character_choice> choices =
        script_cast::character_choices(game);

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

int speaker_selected(core::state &game, const data::script_line *line) {
    if (line == nullptr || line->speaker.empty()) {
        return 0;
    }

    const std::vector<script_cast::character_choice> choices =
        script_cast::character_choices(game);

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
void draw_music_row(core::state &game, frame_state &frame, const rect &view,
                    script_state &state, const data::script_line *line,
                    const rect &content, float y, const text_style &label_style,
                    float alpha) {
    const props_row row = props_row_boxes(content, y);

    frame.text->draw(*frame.draw,
                     engine::i18n::tr(engine::i18n::key::scriptMusicLabel),
                     row.label, label_style);

    close_scrolled_dropdown({.view = view, .value_box = row.box},
                            state.music_open);

    const bool was = state.music_open;

    chrome_dropdown(
        frame, widget_key("script-music"), row.box,
        cached_music_options(state, game), music_selected(game, line),
        state.music_open, alpha,
        [&game, &state](int index) {
            data::script_line *current = selected_line(game);
            const data::map *map = bound_map(game);

            if (current == nullptr || map == nullptr) {
                return;
            }

            current->music_id =
                index <= 0 ||
                        static_cast<std::size_t>(index) > map->musics.size()
                    ? std::string()
                    : map->musics.at(static_cast<std::size_t>(index) - 1).id;

            save_script(game);
            play_line_music(game, state, map, current);
        },
        true, true,
        {
            .pad_left = 10.0F,
            .pad_right = 26.0F,
            .arrow_right = arrow_margin_tight,
        },
        &state.dropdown_area);

    if (!was && state.music_open) {
        close_dropdowns(state, &state.music_open);
    }
}

/// The map scene the line's scene entry points at; disabled while the bound map
/// has no scenes.
void draw_scene_row(core::state &game, frame_state &frame, const rect &view,
                    script_state &state, const rect &content, float y,
                    const text_style &label_style, float alpha) {
    const props_row row = props_row_boxes(content, y);

    frame.text->draw(*frame.draw,
                     engine::i18n::tr(engine::i18n::key::scriptSceneLabel),
                     row.label, label_style);

    close_scrolled_dropdown({.view = view, .value_box = row.box},
                            state.scene_open);

    const bool was = state.scene_open;

    const data::map *map = bound_map(game);
    const bool scene_pickable = map != nullptr && !map->scenes.empty();

    chrome_dropdown(
        frame, widget_key("script-scene"), row.box,
        cached_scene_options(state, game), scene_selected(game),
        state.scene_open, alpha,
        [&game](int index) {
            data::script_scene_entry *entry = selected_scene(game);

            if (entry == nullptr) {
                return;
            }

            entry->map_scene = index;

            save_script(game);
        },
        scene_pickable, true,
        {
            .pad_left = 10.0F,
            .pad_right = 26.0F,
            .arrow_right = arrow_margin_tight,
        },
        &state.dropdown_area);

    if (!was && state.scene_open) {
        close_dropdowns(state, &state.scene_open);
    }
}

void draw_speaker_row(core::state &game, frame_state &frame, const rect &view,
                      script_state &state, const data::script_line *line,
                      const rect &content, float y,
                      const text_style &label_style, float alpha) {
    const props_row row = props_row_boxes(content, y);

    frame.text->draw(*frame.draw,
                     engine::i18n::tr(engine::i18n::key::scriptSpeakerLabel),
                     row.label, label_style);

    close_scrolled_dropdown({.view = view, .value_box = row.box},
                            state.speaker_open);

    const bool was = state.speaker_open;

    chrome_dropdown(
        frame, widget_key("script-speaker"), row.box,
        cached_speaker_options(state, game), speaker_selected(game, line),
        state.speaker_open, alpha,
        [&game](int index) {
            data::script_line *current = selected_line(game);

            if (current == nullptr) {
                return;
            }

            const std::vector<script_cast::character_choice> choices =
                script_cast::character_choices(game);

            current->speaker =
                index <= 0 || static_cast<std::size_t>(index) > choices.size()
                    ? std::string()
                    : choices.at(static_cast<std::size_t>(index) - 1).id;

            save_script(game);
        },
        true, true,
        {
            .pad_left = 10.0F,
            .pad_right = 26.0F,
            .arrow_right = arrow_margin_tight,
        },
        &state.dropdown_area);

    if (!was && state.speaker_open) {
        close_dropdowns(state, &state.speaker_open);
    }
}

/// The dialogue text caption and its editor, the last row of the props block;
/// the editor is disabled while a preview owns the text.
void draw_dialogue_text_row(core::state &game, frame_state &frame,
                            script_state &state, data::script_line *line,
                            float alpha, const rect &content, float &y) {
    frame.text->draw(
        *frame.draw, engine::i18n::tr(engine::i18n::key::scriptDialogueText),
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

    if (chrome_text_area(frame, widget_key("script-line-text"), area, state,
                         enabled, alpha) &&
        line != nullptr) {
        line->text = state.line_text;
        save_script(game);
    }

    y += text_area_height + props_margin_bottom;
}

void draw_props(core::state &game, frame_state &frame, const rect &view,
                script_state &state, float alpha, const rect &content,
                float &y) {
    data::script_line *line = selected_line(game);

    const text_style label_style =
        make_text_style(engine::ui::theme::small_size,
                        engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, row_height);

    draw_music_row(game, frame, view, state, line, content, y, label_style,
                   alpha);

    y += row_height + prop_row_gap;

    draw_scene_row(game, frame, view, state, content, y, label_style, alpha);

    y += row_height + prop_row_gap;

    draw_speaker_row(game, frame, view, state, line, content, y, label_style,
                     alpha);

    y += row_height + props_margin_bottom;

    draw_dialogue_text_row(game, frame, state, line, alpha, content, y);
}
} // namespace

void draw_left_column(core::state &game, frame_state &frame,
                      script_state &state, float alpha) {
    const rect panel = editor_left_column(frame);

    engine::ui::panel_surface(
        frame, panel,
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

    const float height = panel_padding_y + left_content_height(game);

    const float inner_width =
        scroll_content_width(scroll_view, height) - (panel_padding_x * 2.0F);

    const rect content{
        .x = scroll_view.x + panel_padding_x,
        .y = scroll_view.y + panel_padding_y,
        .w = std::max(0.0F, inner_width),
        .h = 0.0F,
    };

    const float offset =
        scroll_area(frame, widget_key(left_scroll_name), scroll_view, height);

    float y = scroll_view.y + panel_padding_y - offset + props_margin_top;

    draw_props(game, frame, scroll_view, state, alpha, content, y);
    draw_actors(game, frame, scroll_view, state, alpha, content, y);

    scroll_area_end(frame, widget_key(left_scroll_name), scroll_view,
                    {.content_height = height, .offset = offset}, alpha);

    draw_add_actor(
        game, frame, state, alpha,
        {.x = content.x, .width = content.w, .bottom = view.bottom()});
}
} // namespace manotete::game::ui::script_edit
