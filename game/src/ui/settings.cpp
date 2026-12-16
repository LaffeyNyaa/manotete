#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;

namespace theme = engine::ui::theme;

constexpr int tab_count = 3;
constexpr int display_mode_count = 2;
constexpr float tab_gap = 6.0F;
constexpr float tab_row_gap = 12.0F;
constexpr float content_gap = 28.0F;
constexpr float tab_fade_speed = 9.0F;
constexpr float volume_max = 1.0F;
constexpr float checkbox_size = 24.0F;

constexpr std::array<std::string_view, 3> tab_keys = {
    engine::i18n::key::tabVideo,
    engine::i18n::key::tabAudio,
    engine::i18n::key::menuSettings,
};

constexpr std::array<std::string_view, 2> display_mode_keys = {
    engine::i18n::key::settingsFullscreen,
    engine::i18n::key::settingsWindowed,
};

/** Localized dropdown labels. The dropdown panel takes string vectors, so the
    names are cached and rebuilt only when the language changes; the option
    sets themselves are fixed. */
struct localized_labels {
    std::string language;
    std::vector<std::string> display_modes;
    std::vector<std::string> languages;
};

/** Holds the cached labels because both dropdowns read them on every frame. */
class dropdown_label_cache {
  public:
    const localized_labels &labels() {
        const std::string_view language = engine::i18n::language();

        if (cache_.language == language) {
            return cache_;
        }

        cache_.language = language;
        cache_.display_modes.clear();
        cache_.languages.clear();

        std::ranges::transform(display_mode_keys,
                               std::back_inserter(cache_.display_modes),
                               [](std::string_view key) {
                                   return std::string(engine::i18n::tr(key));
                               });

        const std::vector<engine::i18n::language_option> &options =
            engine::i18n::available_languages();

        cache_.languages.reserve(options.size());

        std::ranges::transform(options, std::back_inserter(cache_.languages),
                               [](const engine::i18n::language_option &item) {
                                   return item.name;
                               });

        return cache_;
    }

  private:
    localized_labels cache_;
};

const localized_labels &dropdown_labels() {
    static dropdown_label_cache instance;
    return instance.labels();
}

std::string volume_label(std::string_view key, float value) {
    return engine::i18n::format(engine::i18n::key::settingsVolumeValue,
                                engine::i18n::tr(key),
                                static_cast<int>(std::lround(value * 100.0F)));
}

rect tab_row_box(const frame_state &frame) {
    const rect body = page_body(frame, tab_row_gap);
    return {.x = body.x, .y = body.y, .w = body.w, .h = header_height};
}

rect tab_box(const frame_state &frame, int index) {
    const rect row = tab_row_box(frame);
    const float width = (row.w - (tab_gap * (tab_count - 1))) / tab_count;

    return {
        .x = row.x + (static_cast<float>(index) * (width + tab_gap)),
        .y = row.y,
        .w = width,
        .h = row.h,
    };
}

/** The area a tab page draws its rows into. */
rect content_box(const frame_state &frame) {
    const rect row = tab_row_box(frame);
    const rect body = page_body(frame, tab_row_gap);

    return {
        .x = row.x,
        .y = row.bottom() + content_gap,
        .w = row.w,
        .h = body.bottom() - row.bottom() - content_gap,
    };
}

/** How many control rows the visible tab stacks, which is what its scroll band
    is measured from; an unknown tab keeps the shortest page. */
float tab_row_count(const settings_state &state) {
    switch (state.tab) {
    case 1:
        return 2.0F;
    case 2:
        return 3.0F;
    default:
        return 1.0F;
    }
}

void draw_tabs(core::state &game, settings_state &state, bool enabled) {
    frame_state &frame = game.ui->frame();

    for (int index = 0; index < tab_count; ++index) {
        const bool selected = index == state.tab;

        if (engine::ui::tab(frame, widget_key("settings-tab", index),
                            tab_box(frame, index),
                            engine::i18n::tr(tab_keys.at(index)), selected) &&
            !selected && enabled) {
            state.pending_tab = index;
            state.display_open = false;
            state.language_open = false;
            engine::ui::scroll_reset(frame, widget_key("settings-page"));
        }
    }
}

/** Fades the current page out, swaps to the pending tab, then fades it in. */
void advance_tab_fade(frame_state &frame, settings_state &state) {
    const float step = frame.dt * tab_fade_speed;

    if (state.pending_tab >= 0) {
        state.tab_fade = std::max(0.0F, state.tab_fade - step);

        if (state.tab_fade <= 0.0F) {
            state.tab = state.pending_tab;
            state.pending_tab = -1;
        }
    } else if (state.tab_fade < 1.0F) {
        state.tab_fade = std::min(1.0F, state.tab_fade + step);
    }
}

void draw_video(core::state &game, settings_state &state, const rect &content,
                panel_block &panels) {
    frame_state &frame = game.ui->frame();
    const row_boxes row = split_row(content, content.y + row_gap);

    const std::vector<std::string> &labels = dropdown_labels().display_modes;

    dropdown_state view{
        .open = state.display_open,
        .selected =
            std::clamp(game.settings.display_mode, 0, display_mode_count - 1),
    };

    panels.cover(view.open, row.control, labels.size());

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::settingsDisplayMode));

#ifdef __ANDROID__
    const bool enabled = false;
#else
    const bool enabled = true;
#endif

    dropdown_field(
        frame, widget_key("settings-display-mode"), row.control, labels, view,
        [&game](int index) {
            if (index == game.settings.display_mode) {
                return;
            }

            game.settings.display_mode = index;

            core::apply_display_mode(game, index);
            core::save_settings(game);
        },
        enabled);

    state.display_open = view.open;
}

void draw_audio(core::state &game, const rect &content) {
    frame_state &frame = game.ui->frame();
    row_boxes row = split_row(content, content.y + row_gap);

    field_label(frame, row.label,
                volume_label(engine::i18n::key::settingsMusicVolume,
                             game.settings.music_volume));

    if (engine::ui::slider(frame, widget_key("settings-music-volume"),
                           row.control, game.settings.music_volume, 0.0F,
                           volume_max)) {
        game.audio->set_music_volume(game.settings.music_volume);
        core::save_settings(game);
    }

    row = split_row(content, row.control.bottom() + row_gap);

    field_label(frame, row.label,
                volume_label(engine::i18n::key::settingsVoiceVolume,
                             game.settings.voice_volume));

    if (engine::ui::slider(frame, widget_key("settings-voice-volume"),
                           row.control, game.settings.voice_volume, 0.0F,
                           volume_max)) {
        game.audio->set_voice_volume(game.settings.voice_volume);
        core::save_settings(game);
    }
}

struct game_rows {
    row_boxes nickname;
    row_boxes fps;
    row_boxes language;
};

game_rows game_layout(const rect &content) {
    game_rows rows;

    rows.nickname = split_row(content, content.y + row_gap);

    rows.fps = split_row(content, rows.nickname.control.bottom() + row_gap);

    rows.language = split_row(content, rows.fps.control.bottom() + row_gap);

    return rows;
}

void draw_game(core::state &game, settings_state &state, const rect &content,
               panel_block &panels) {
    frame_state &frame = game.ui->frame();
    const game_rows rows = game_layout(content);

    const std::vector<engine::i18n::language_option> &languages =
        engine::i18n::available_languages();

    const std::vector<std::string> &labels = dropdown_labels().languages;

    dropdown_state view{.open = state.language_open, .selected = 0};

    for (std::size_t index = 0; index < languages.size(); ++index) {
        if (languages.at(index).code == game.settings.language) {
            view.selected = static_cast<int>(index);
            break;
        }
    }

    panels.cover(view.open, rows.language.control, labels.size());

    field_label(frame, rows.nickname.label,
                engine::i18n::tr(engine::i18n::key::settingsPlayerName));

    text_field(frame, widget_key("settings-nickname"), rows.nickname.control,
               game.field_texts, game.nickname_buffer);

    field_label(frame, rows.fps.label,
                engine::i18n::tr(engine::i18n::key::settingsShowFps));

    const widget_id row_id = widget_key("settings-fps-row");

    const rect row_box{
        .x = content.x,
        .y = rows.fps.label.y,
        .w = content.w,
        .h = rows.fps.label.h,
    };

    if (engine::ui::pressable(frame, row_id, row_box, frame.state(row_id),
                              true)) {
        game.settings.show_fps = !game.settings.show_fps;
        core::save_settings(game);
    }

    const rect box{
        .x = rows.fps.control.x,
        .y = rows.fps.control.y + ((rows.fps.control.h - checkbox_size) * 0.5F),
        .w = checkbox_size,
        .h = checkbox_size,
    };

    engine::ui::checkbox(frame, widget_key("settings-fps"), box,
                         game.settings.show_fps);

    field_label(frame, rows.language.label,
                engine::i18n::tr(engine::i18n::key::settingsLanguage));

    dropdown_field(
        frame, widget_key("settings-language"), rows.language.control, labels,
        view, [&game](int index) {
            const std::vector<engine::i18n::language_option> &options =
                engine::i18n::available_languages();

            if (index < 0 ||
                static_cast<std::size_t>(index) >= options.size()) {
                return;
            }

            const std::string &code =
                options.at(static_cast<std::size_t>(index)).code;

            if (code == game.settings.language) {
                return;
            }

            game.settings.language = code;

            engine::i18n::set_language(code);
            core::apply_title(game);
            core::save_settings(game);
            game.language_changed = true;
        });

    state.language_open = view.open;
}
} // namespace

void draw_settings(core::state &game) {
    frame_state &frame = game.ui->frame();

    frame.draw->fill(frame.viewport, theme::backdrop);

    if (game.settings_view == nullptr) {
        game.settings_view = std::make_unique<settings_state>();
    }

    settings_state &state = *game.settings_view;

    advance_tab_fade(frame, state);

    const bool settled = state.pending_tab < 0 && state.tab_fade >= 1.0F;

    if (!settled) {
        frame.interactive = false;
    }

    if (frame.interactive && escape_pressed(frame)) {
        if (frame.focus_id != 0) {
            consume_escape(frame);
            frame.focus_id = 0;
        } else if (state.display_open || state.language_open) {
            consume_escape(frame);
            state.display_open = false;
            state.language_open = false;
        }
    }

    if (page_header(frame, engine::i18n::tr(engine::i18n::key::menuSettings))) {
        core::save_settings(game);
        core::set_screen(game, core::screen::Menu);
    }

    draw_tabs(game, state, settled);

    const rect content = content_box(frame);
    panel_block panels(frame);

    // Every tab's row band scrolls inside the page body, so a short window
    // reaches the last rows instead of losing them under the page edge.
    const float rows = tab_row_count(state);

    const float page_height = rows * (engine::ui::row_height + row_gap);

    const engine::ui::widget_id scroll_id = widget_key("settings-page");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, content, page_height);

    const rect page{
        .x = content.x,
        .y = content.y - offset,
        .w = engine::ui::widget_detail::scroll_content_width(content,
                                                             page_height),
        .h = content.h,
    };

    switch (state.tab) {
    case 1:
        draw_audio(game, page);
        break;

    case 2:
        draw_game(game, state, page, panels);
        break;

    default:
        draw_video(game, state, page, panels);
        break;
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, content,
        {.content_height = page_height, .offset = offset}, 1.0F);

    if (state.tab_fade < 1.0F) {
        frame.draw->fill(content,
                         theme::backdrop.with_alpha(static_cast<std::uint8_t>(
                             (1.0F - state.tab_fade) * 255.0F)));
    }
}
} // namespace manotete::game::ui
