#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_text_area.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {

namespace {

using engine::ui::corners;
using engine::ui::make_text_style;
using engine::ui::row_height;

constexpr float arrow_margin_tight = 2.0f;
constexpr float label_column = 56.0f;
constexpr float label_gap = 8.0f;
constexpr float prop_row_gap = 6.0f;
constexpr float prop_rows = 3.0f;
constexpr float props_margin_top = 6.0f;
constexpr float props_margin_bottom = 8.0f;
constexpr float text_label_height = 22.0f;
constexpr float text_label_gap = 5.0f;
constexpr float text_area_height = 96.0f;
constexpr float card_padding_x = 12.0f;
constexpr float card_padding_top = 10.0f;
constexpr float card_padding_bottom = 12.0f;
constexpr float card_header_height = 38.0f;
constexpr float card_header_gap = 8.0f;
constexpr float card_field_height = 37.5f;
constexpr float card_field_gap = 6.0f;
constexpr float card_margin_bottom = 12.0f;
constexpr float add_button_padding = 14.0f;
constexpr float add_button_height = 36.0f;
constexpr float add_button_margin_top = 8.0f;
constexpr float left_padding_bottom = 14.0f;
constexpr float scroll_gutter = 10.0f;

/** Position encoding of the center slot; a lone actor always stores it so the
    data matches the single option its disabled dropdown shows. */
constexpr int lone_actor_position = 0;

float actor_card_height() {
    return card_padding_top + card_padding_bottom + card_header_height +
           card_header_gap + engine::ui::theme::stroke * 2.0f +
           static_cast<float>(actor_fields) * card_field_height +
           static_cast<float>(actor_fields - 1) * card_field_gap;
}

float left_content_height(core::state &game) {
    const data::script_line *line = selected_line(game);
    const std::size_t actors = line == nullptr ? 0 : line->actors.size();

    return props_margin_top + prop_rows * row_height +
           (prop_rows - 1.0f) * prop_row_gap + props_margin_bottom +
           text_label_height + text_label_gap + text_area_height +
           props_margin_bottom + section_margin_top + section_line_height +
           section_margin_bottom +
           static_cast<float>(actors) *
               (actor_card_height() + card_margin_bottom);
}

/** The music labels of the script's bound map, shared with the popup and
    rebuilt only when the map or the language changes. */
std::shared_ptr<const std::vector<std::string>>
cached_music_options(script_state &view, core::state &game) {
    const data::map *map = bound_map(game);

    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

    key = engine::core::fnv1a(
        engine::i18n::tr(engine::i18n::key::scriptMusicNone), key);

    if (map != nullptr) {
        key = engine::core::fnv1a(map->id, key);

        for (const data::music_track &track : map->musics) {
            key = engine::core::fnv1a(track.id, key);
            key = engine::core::fnv1a(track.name, key);
        }
    }

    if (view.music_options == nullptr || view.music_options_key != key) {
        std::vector<std::string> options;

        options.reserve(map == nullptr ? 1 : map->musics.size() + 1);

        options.push_back(
            std::string(engine::i18n::tr(engine::i18n::key::scriptMusicNone)));

        if (map != nullptr) {
            for (const data::music_track &track : map->musics) {
                options.push_back(track.name);
            }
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

    const std::size_t index = map->music_index(line->music_id);

    return index == SIZE_MAX ? 0 : static_cast<int>(index) + 1;
}

/** The scene labels of the script's bound map, shared with the popup and
    rebuilt only when the map or the language changes. */
std::shared_ptr<const std::vector<std::string>>
cached_scene_options(script_state &view, core::state &game) {
    const data::map *map = bound_map(game);

    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

    key = engine::core::fnv1a(
        engine::i18n::tr(engine::i18n::key::scriptSceneEmpty), key);

    if (map != nullptr) {
        key = engine::core::fnv1a(map->id, key);

        for (const data::scene &entry : map->scenes) {
            key = engine::core::fnv1a(entry.name, key);
        }
    }

    if (view.scene_options == nullptr || view.scene_options_key != key) {
        std::vector<std::string> options;

        if (map == nullptr || map->scenes.empty()) {
            options.push_back(std::string(
                engine::i18n::tr(engine::i18n::key::scriptSceneEmpty)));
        } else {
            options.reserve(map->scenes.size());

            for (const data::scene &entry : map->scenes) {
                options.push_back(entry.name);
            }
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

    if (scene == nullptr || map == nullptr || scene->map_scene < 0 ||
        static_cast<std::size_t>(scene->map_scene) >= map->scenes.size()) {
        return 0;
    }

    return scene->map_scene;
}

/** The character labels of the speaker dropdown, shared with its popup and
    rebuilt only when the character list or the language changes. */
std::shared_ptr<const std::vector<std::string>>
cached_speaker_options(script_state &view, core::state &game) {
    const std::vector<data::character> &characters = game.data->characters();

    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

    key = engine::core::fnv1a(engine::i18n::tr(engine::i18n::key::scriptNone),
                              key);

    for (const data::character &character : characters) {
        key = engine::core::fnv1a(character.id, key);
        key = engine::core::fnv1a(character.name, key);
    }

    if (view.speaker_options == nullptr || view.speaker_options_key != key) {
        std::vector<std::string> options;

        options.reserve(characters.size() + 1);

        options.push_back(
            std::string(engine::i18n::tr(engine::i18n::key::scriptNone)));

        for (const data::character &character : characters) {
            options.push_back(character.name);
        }

        view.speaker_options = std::make_shared<const std::vector<std::string>>(
            std::move(options));

        view.speaker_options_key = key;
    }

    return view.speaker_options;
}

int speaker_selected(core::state &game, const data::script_line *line) {
    if (line == nullptr || line->speaker.empty()) {
        return 0;
    }

    const std::vector<data::character> &characters = game.data->characters();

    for (std::size_t index = 0; index < characters.size(); ++index) {
        if (characters[index].id == line->speaker) {
            return static_cast<int>(index) + 1;
        }
    }

    return 0;
}

void draw_props(core::state &game, frame_state &frame, script_state &state,
                float alpha, const rect &content, float &y) {
    data::script_line *line = selected_line(game);

    const float dropdown_x = content.x + 64.0f;
    const float dropdown_width = content.right() - dropdown_x;

    const text_style label_style =
        make_text_style(16, engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, row_height);

    const rect music_label{content.x, y, label_column, row_height};

    frame.text->draw(*frame.draw,
                     engine::i18n::tr(engine::i18n::key::scriptMusicLabel),
                     music_label, label_style);

    const rect music_box{dropdown_x, y, dropdown_width, row_height};
    const bool music_was = state.music_open;

    chrome_dropdown(
        frame, widget_key("script-music"), music_box,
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
                    : map->musics[static_cast<std::size_t>(index) - 1].id;

            save_script(game);
            play_line_music(game, state, map, current);
        },

        true, true, 10.0f, 26.0f, arrow_margin_tight, &state.dropdown_area);

    if (!music_was && state.music_open) {
        close_dropdowns(state, &state.music_open);
    }

    y += row_height + prop_row_gap;

    frame.text->draw(*frame.draw,
                     engine::i18n::tr(engine::i18n::key::scriptSceneLabel),
                     {content.x, y, label_column, row_height}, label_style);

    const rect scene_box{dropdown_x, y, dropdown_width, row_height};
    const bool scene_was = state.scene_open;

    const data::map *map = bound_map(game);
    const bool scene_pickable = map != nullptr && !map->scenes.empty();

    chrome_dropdown(
        frame, widget_key("script-scene"), scene_box,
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

        scene_pickable, true, 10.0f, 26.0f, arrow_margin_tight,
        &state.dropdown_area);

    if (!scene_was && state.scene_open) {
        close_dropdowns(state, &state.scene_open);
    }

    y += row_height + prop_row_gap;

    frame.text->draw(*frame.draw,
                     engine::i18n::tr(engine::i18n::key::scriptSpeakerLabel),
                     {content.x, y, label_column, row_height}, label_style);

    const rect speaker_box{dropdown_x, y, dropdown_width, row_height};
    const bool speaker_was = state.speaker_open;

    chrome_dropdown(
        frame, widget_key("script-speaker"), speaker_box,
        cached_speaker_options(state, game), speaker_selected(game, line),
        state.speaker_open, alpha,
        [&game](int index) {
            data::script_line *current = selected_line(game);

            if (current == nullptr) {
                return;
            }

            const std::vector<data::character> &characters =
                game.data->characters();

            current->speaker =
                index <= 0 ||
                        static_cast<std::size_t>(index) > characters.size()
                    ? std::string()
                    : characters[static_cast<std::size_t>(index) - 1].id;

            save_script(game);
        },

        true, true, 10.0f, 26.0f, arrow_margin_tight, &state.dropdown_area);

    if (!speaker_was && state.speaker_open) {
        close_dropdowns(state, &state.speaker_open);
    }

    y += row_height + props_margin_bottom;

    frame.text->draw(
        *frame.draw, engine::i18n::tr(engine::i18n::key::scriptDialogueText),
        {content.x, y, content.w, text_label_height},

        make_text_style(16, engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, text_label_height));

    y += text_label_height + text_label_gap;

    const rect area{content.x, y, content.w, text_area_height};
    const bool enabled = line != nullptr && !state.preview_active;

    if (chrome_text_area(frame, widget_key("script-line-text"), area, state,
                         enabled, alpha) &&
        line != nullptr) {
        line->text = state.line_text;
        save_script(game);
    }

    y += text_area_height + props_margin_bottom;
}

void draw_actors(core::state &game, frame_state &frame, script_state &state,
                 float alpha, const rect &content, float &y) {
    data::script_line *line = selected_line(game);

    y += section_margin_top;

    chrome_section_title(
        frame, {content.x, y - section_glyph_offset, content.w, section_height},

        engine::i18n::tr(engine::i18n::key::scriptSpeakers), alpha);

    y += section_line_height + section_margin_bottom;

    const std::size_t actors = line == nullptr ? 0 : line->actors.size();

    if (actors == 1 && line->actors.front().position != lone_actor_position) {
        line->actors.front().position = lone_actor_position;
        save_script(game);
    }

    std::vector<std::string> character_options;
    std::vector<std::string> position_options;

    std::array<std::string_view, actor_fields> field_labels{
        engine::i18n::tr(engine::i18n::key::scriptSpeakerCharacter),
        engine::i18n::tr(engine::i18n::key::scriptSpeakerExpression),
        engine::i18n::tr(engine::i18n::key::scriptSpeakerPosition)};

    std::array<float, actor_fields> field_label_widths{};

    const text_style field_label_style =
        make_text_style(14, engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, card_field_height);

    if (actors > 0) {
        character_options.reserve(game.data->characters().size() + 1);

        character_options.push_back(std::string(
            engine::i18n::tr(engine::i18n::key::scriptSelectCharacter)));

        for (const data::character &character : game.data->characters()) {
            character_options.push_back(character.name);
        }

        position_options.reserve(3);

        if (actors <= 1) {
            position_options.push_back(std::string(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerCenter)));
        } else if (actors == 2) {
            position_options.push_back(std::string(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerLeft)));

            position_options.push_back(std::string(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerRight)));
        } else {
            position_options.push_back(std::string(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerCenter)));

            position_options.push_back(std::string(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerLeft)));

            position_options.push_back(std::string(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerRight)));
        }

        for (std::size_t field = 0; field < actor_fields; ++field) {
            field_label_widths[field] =
                std::max(label_column, frame.text->measure(field_labels[field],
                                                           field_label_style));
        }
    }

    const std::string_view remove_label =
        engine::i18n::tr(engine::i18n::key::commonDelete);

    const float remove_width = button_width(frame, remove_label, 18, 10.0f);

    const text_style title_style = make_text_style(
        16, engine::ui::theme::body_text.scaled_alpha(alpha), text_align::Left,
        card_header_height, engine::ui::font_face::Title);

    const corners card_radius{10.0f};

    for (std::size_t row = 0; row < actors; ++row) {
        const rect card{content.x, y, content.w, actor_card_height()};

        frame.draw->fill_rounded(
            card, engine::ui::theme::surface.scaled_alpha(alpha), card_radius);

        frame.draw->stroke(card, engine::ui::theme::border.scaled_alpha(alpha),
                           card_radius, engine::ui::theme::stroke);

        const rect inner =
            card.inset(card_padding_x + engine::ui::theme::stroke,
                       card_padding_top + engine::ui::theme::stroke,
                       card_padding_x + engine::ui::theme::stroke,
                       card_padding_bottom + engine::ui::theme::stroke);

        std::string title{
            engine::i18n::tr(engine::i18n::key::scriptSpeakerCharacter)};

        title += ' ';
        title += std::to_string(row + 1);

        frame.text->draw(*frame.draw, title,
                         {inner.x, inner.y, inner.w, card_header_height},

                         title_style);

        const rect remove_box{inner.right() - remove_width, inner.y,
                              remove_width, card_header_height};

        const widget_id remove_id = widget_key("script-actor-remove", row);

        if (chrome_button(frame, remove_id, remove_box, remove_label, alpha,
                          false, true, true, 18)) {
            line->actors.erase(line->actors.begin() +
                               static_cast<std::ptrdiff_t>(row));

            if (line->actors.size() == 1) {
                line->actors.front().position = lone_actor_position;
            }

            state.actor_open.fill({});
            save_script(game);
            break;
        }

        float field_y = inner.y + card_header_height + card_header_gap;

        for (std::size_t field = 0; field < actor_fields; ++field) {
            const rect field_box{inner.x, field_y, inner.w, card_field_height};

            const float field_label_width = field_label_widths[field];

            frame.text->draw(*frame.draw, field_labels[field],

                             {field_box.x, field_box.y, field_label_width,
                              card_field_height},

                             field_label_style);

            const rect box{
                field_box.x + field_label_width + label_gap, field_box.y,
                field_box.w - field_label_width - label_gap, card_field_height};

            const data::script_actor &actor = line->actors[row];

            std::vector<std::string> expression_options;
            int selected = 0;

            if (field == 0) {
                const std::vector<data::character> &characters =
                    game.data->characters();

                for (std::size_t index = 0; index < characters.size();
                     ++index) {
                    if (characters[index].id == actor.character_id) {
                        selected = static_cast<int>(index) + 1;
                        break;
                    }
                }
            } else if (field == 1) {
                const data::character *character =
                    character_by_id(game, actor.character_id);

                if (character != nullptr) {
                    expression_options.reserve(character->expressions.size());

                    for (std::size_t index = 0;
                         index < character->expressions.size(); ++index) {
                        expression_options.push_back(
                            character->expressions[index].name);

                        if (character->expressions[index].name ==
                            actor.expression) {
                            selected = static_cast<int>(index);
                        }
                    }
                }
            } else {
                selected = actors == 2 ? (actor.position == 2 ? 1 : 0)
                                       : std::clamp(actor.position, 0, 2);
            }

            const std::vector<std::string> &options =
                field == 0   ? character_options
                : field == 1 ? expression_options
                             : position_options;

            bool &open = state.actor_open[row][field];
            const bool was = open;

            const bool position_field = field == 2;

            chrome_dropdown(
                frame, widget_key("script-actor", row * actor_fields + field),
                box, options, selected, open, alpha,
                [&game, row, field](int index) {
                    apply_actor_change(game, row, field, index);
                },

                !position_field || actors > 1, true, 10.0f, 26.0f,
                arrow_margin_tight, &state.dropdown_area);

            if (!was && open) {
                close_dropdowns(state, &open);
            }

            field_y += card_field_height + card_field_gap;
        }

        y += actor_card_height() + card_margin_bottom;
    }
}

void draw_add_actor(core::state &game, frame_state &frame, script_state &state,
                    float alpha, float x, float width, float bottom) {
    data::script_line *line = selected_line(game);

    if (line == nullptr || line->actors.size() >= data::script_actor_limit) {
        return;
    }

    const std::string_view label =
        engine::i18n::tr(engine::i18n::key::scriptSpeakerAdd);

    const float add_width = button_width(frame, label, 18, add_button_padding);

    const rect box{x, bottom - left_padding_bottom - add_button_height,
                   std::min(add_width, width), add_button_height};

    if (chrome_button(frame, widget_key("script-speaker-add"), box, label,
                      alpha, false, false, !state.preview_active, 18)) {
        line->actors.emplace_back();

        if (line->actors.size() == 2) {
            line->actors.back().position =
                line->actors.front().position == 2 ? 1 : 2;
        }

        save_script(game);
    }
}

} // namespace

void draw_left_column(core::state &game, frame_state &frame,
                      script_state &state, float alpha) {
    const rect panel = editor_left_column(frame);
    const corners radius{engine::ui::theme::panel_radius};

    frame.draw->fill_rounded(
        panel, engine::ui::theme::panel.with_alpha(0xF0).scaled_alpha(alpha),
        radius);

    frame.draw->stroke(panel, engine::ui::theme::border.scaled_alpha(alpha),
                       radius, engine::ui::theme::stroke);

    const rect view = panel.inset(engine::ui::theme::stroke);

    const float reserved =
        add_button_margin_top + add_button_height + left_padding_bottom;

    const rect scroll_view{view.x, view.y, view.w,
                           std::max(0.0f, view.h - reserved)};

    const float height = panel_padding_y + left_content_height(game);
    const float gutter = height > scroll_view.h ? scroll_gutter : 0.0f;

    const rect content{scroll_view.x + panel_padding_x,
                       scroll_view.y + panel_padding_y,
                       scroll_view.w - panel_padding_x * 2.0f - gutter, 0.0f};

    const float offset = scroll_area(frame, widget_key("script-left-scroll"),
                                     scroll_view, height);

    float y = scroll_view.y + panel_padding_y - offset + props_margin_top;

    draw_props(game, frame, state, alpha, content, y);
    draw_actors(game, frame, state, alpha, content, y);

    scroll_area_end(frame, widget_key("script-left-scroll"), scroll_view,
                    height, offset);

    draw_add_actor(game, frame, state, alpha, content.x, content.w,
                   view.bottom());
}

} // namespace manotete::game::ui::script_edit
