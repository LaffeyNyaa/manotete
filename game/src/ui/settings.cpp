#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui {
namespace {
struct settings_local {
    static void draw_tabs(core::game &game, settings_state &state,
                          bool enabled);

    static void draw_video(core::game &game, settings_state &state,
                           const rect &content, panel_block &panels);

    static void draw_audio(core::game &game, const rect &content);

    static void draw_game(core::game &game, settings_state &state,
                          const rect &content, panel_block &panels);

    static void advance_tab_fade(frame &frame, settings_state &state);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;

namespace theme = engine::ui::theme;

constexpr int display_mode_count = 2;
constexpr float tab_row_gap = 12.0F;
constexpr float content_gap = 28.0F;
constexpr float tab_fade_speed = 9.0F;
constexpr float volume_max = 1.0F;

constexpr std::array<std::string_view, 3> tab_keys = {
    engine::i18n::key::tabVideo,
    engine::i18n::key::tabAudio,
    engine::i18n::key::menuSettings,
};

constexpr std::array<std::string_view, 2> display_mode_keys = {
    engine::i18n::key::settingsFullscreen,
    engine::i18n::key::settingsWindowed,
};

/// Localized dropdown labels. The dropdown panel takes string vectors, so the
/// names are cached and rebuilt only when the language changes; the option
/// sets themselves are fixed.
struct localized_labels {
    std::string language;
    std::vector<std::string> display_modes;
    std::vector<std::string> languages;
};

/// Holds the cached labels because both dropdowns read them on every frame.
struct dropdown_label_cache {
    static dropdown_label_cache &instance() {
        static dropdown_label_cache instance;
        return instance;
    }

    const localized_labels &labels() {
        const std::string_view language = engine::i18n::locale::language();

        if (cache.language == language) {
            return cache;
        }

        cache.language = language;
        cache.display_modes.clear();
        cache.languages.clear();

        std::ranges::transform(display_mode_keys,
                               std::back_inserter(cache.display_modes),
                               [](std::string_view key) {
                                   return std::string(engine::i18n::tr(key));
                               });

        const std::vector<engine::i18n::language_option> &options =
            engine::i18n::locale::available_languages();

        cache.languages.reserve(options.size());

        std::ranges::transform(options, std::back_inserter(cache.languages),
                               [](const engine::i18n::language_option &item) {
                                   return item.name;
                               });

        return cache;
    }

    localized_labels cache;
};

std::string volume_label(std::string_view key, float value) {
    return engine::i18n::format(engine::i18n::key::settingsVolumeValue,
                                engine::i18n::tr(key),
                                static_cast<int>(std::lround(value * 100.0F)));
}

rect tab_row_box(const frame &frame) {
    const rect body = page_body(frame, tab_row_gap);
    return {.x = body.x, .y = body.y, .w = body.w, .h = header_height};
}

/// @param frame Current UI frame whose surface draws the widgets.
rect content_box(const frame &frame) {
    const rect row = tab_row_box(frame);
    const rect body = page_body(frame, tab_row_gap);

    return {
        .x = row.x,
        .y = row.bottom() + content_gap,
        .w = row.w,
        .h = body.bottom() - row.bottom() - content_gap,
    };
}

/// How many control rows the visible tab stacks, which is what its scroll band
/// is measured from; an unknown tab keeps the shortest page.
/// @param state Read-only state consulted for this frame.
/// @return Computed value in the units of the surrounding layout.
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

void settings_local::draw_tabs(core::game &game, settings_state &state,
                               bool enabled) {
    frame &frame = game.ui()->frame();

    std::array<std::string_view, tab_keys.size()> labels;

    std::ranges::transform(tab_keys, labels.begin(), [](std::string_view key) {
        return engine::i18n::tr(key);
    });

    const int shown = state.pending_tab.value_or(state.tab);

    const int picked = frame.tab_strips().tab_strip(
        widget_key("settings-tabs"), tab_row_box(frame), shown, labels);

    if (picked < 0 || picked == state.tab || !enabled) {
        return;
    }

    state.pending_tab = picked;
    state.display_open = false;
    state.language_open = false;
    frame.scrolling().scroll_reset(widget_key("settings-page"));
}

/// Fades the current page out, swaps to the pending tab, then fades it in.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
void settings_local::advance_tab_fade(frame &frame, settings_state &state) {
    const float step = frame.metrics().dt() * tab_fade_speed;

    if (state.pending_tab.has_value()) {
        state.tab_fade = std::max(0.0F, state.tab_fade - step);

        if (state.tab_fade <= 0.0F) {
            state.tab = *state.pending_tab;
            state.pending_tab = std::nullopt;
        }
    } else if (state.tab_fade < 1.0F) {
        state.tab_fade = std::min(1.0F, state.tab_fade + step);
    }
}

void settings_local::draw_video(core::game &game, settings_state &state,
                                const rect &content, panel_block &panels) {
    frame &frame = game.ui()->frame();
    const row_boxes row = split_row(content, content.y + row_gap);

    const std::vector<std::string> &labels =
        dropdown_label_cache::instance().labels().display_modes;

    dropdown_state view{
        .open = state.display_open,
        .selected =
            std::clamp(game.settings().display_mode, 0, display_mode_count - 1),
    };

    panels.cover(view.open, row.control, labels.size());

    screen_helpers::field_label(
        frame, row.label,
        engine::i18n::tr(engine::i18n::key::settingsDisplayMode));

#ifdef __ANDROID__
    const bool enabled = false;
#else
    const bool enabled = true;
#endif

    form_helpers::dropdown_field(
        frame, widget_key("settings-display-mode"), row.control, labels, view,
        [&game](int index) {
            if (index == game.settings().display_mode) {
                return;
            }

            game.settings().display_mode = index;

            game.apply_display_mode(index);
            game.save_settings();
        },
        enabled);

    state.display_open = view.open;
}

void settings_local::draw_audio(core::game &game, const rect &content) {
    frame &frame = game.ui()->frame();
    row_boxes row = split_row(content, content.y + row_gap);

    screen_helpers::field_label(
        frame, row.label,
        volume_label(engine::i18n::key::settingsMusicVolume,
                     game.settings().music_volume));

    if (frame.buttons().slider(widget_key("settings-music-volume"), row.control,
                               game.settings().music_volume,
                               {.minimum = 0.0F, .maximum = volume_max})) {
        game.audio()->set_music_volume(game.settings().music_volume);
        game.save_settings();
    }

    row = split_row(content, row.control.bottom() + row_gap);

    screen_helpers::field_label(
        frame, row.label,
        volume_label(engine::i18n::key::settingsVoiceVolume,
                     game.settings().voice_volume));

    if (frame.buttons().slider(widget_key("settings-voice-volume"), row.control,
                               game.settings().voice_volume,
                               {.minimum = 0.0F, .maximum = volume_max})) {
        game.audio()->set_voice_volume(game.settings().voice_volume);
        game.save_settings();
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

void settings_local::draw_game(core::game &game, settings_state &state,
                               const rect &content, panel_block &panels) {
    frame &frame = game.ui()->frame();
    const game_rows rows = game_layout(content);

    const std::vector<engine::i18n::language_option> &languages =
        engine::i18n::locale::available_languages();

    const std::vector<std::string> &labels =
        dropdown_label_cache::instance().labels().languages;

    dropdown_state view{.open = state.language_open, .selected = 0};

    for (std::size_t index = 0; index < languages.size(); ++index) {
        if (languages.at(index).code == game.settings().language) {
            view.selected = index;
            break;
        }
    }

    panels.cover(view.open, rows.language.control, labels.size());

    screen_helpers::field_label(
        frame, rows.nickname.label,
        engine::i18n::tr(engine::i18n::key::settingsPlayerName));

    screen_helpers::text_field(frame, widget_key("settings-nickname"),
                               rows.nickname.control, game.field_texts(),
                               game.nickname_buffer());

    if (form_helpers::toggle_row(
            frame, rows.fps,
            {
                .row_id = widget_key("settings-fps-row"),
                .box_id = widget_key("settings-fps"),
                .label = engine::i18n::tr(engine::i18n::key::settingsShowFps),
                .value = game.settings().show_fps,
            })) {
        game.settings().show_fps = !game.settings().show_fps;
        game.save_settings();
    }

    screen_helpers::field_label(
        frame, rows.language.label,
        engine::i18n::tr(engine::i18n::key::settingsLanguage));

    form_helpers::dropdown_field(
        frame, widget_key("settings-language"), rows.language.control, labels,
        view, [&game](int index) {
            const std::vector<engine::i18n::language_option> &options =
                engine::i18n::locale::available_languages();

            if (static_cast<std::size_t>(index) >= options.size()) {
                return;
            }

            const std::string &code =
                options.at(static_cast<std::size_t>(index)).code;

            if (code == game.settings().language) {
                return;
            }

            game.settings().language = code;

            engine::i18n::locale::set_language(code);
            game.apply_title();
            game.save_settings();
            game.language_changed() = true;
        });

    state.language_open = view.open;
}
} // namespace

void ui::screen_host::draw_settings() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    if (game.settings_view() == nullptr) {
        game.settings_view_slot() = std::make_unique<settings_state>();
    }

    settings_state &state = *game.settings_view();

    settings_local::advance_tab_fade(frame, state);

    const bool settled =
        !state.pending_tab.has_value() && state.tab_fade >= 1.0F;

    if (settled && escape_pressed(frame)) {
        if (frame.focus().focus_id() != 0) {
            screen_helpers::consume_escape(frame);
            frame.focus().set_focus_id(0);
        } else if (state.display_open || state.language_open) {
            screen_helpers::consume_escape(frame);
            state.display_open = false;
            state.language_open = false;
        }
    }

    const bool back = screen_helpers::page_header(
        frame, engine::i18n::tr(engine::i18n::key::menuSettings));

    if (settled && back) {
        game.save_settings();
        game.screens().set_screen(core::screen::Menu);
    }

    settings_local::draw_tabs(game, state, settled);

    std::optional<input_block> page_lock;

    if (!settled) {
        page_lock.emplace(frame);
    }

    const rect content = content_box(frame);
    panel_block panels(frame);

    // Every tab's row band scrolls inside the page body, so a short window
    // reaches the last rows instead of losing them under the page edge.
    const float rows = tab_row_count(state);

    const float page_height = rows * (engine::ui::row_height + row_gap);

    const engine::ui::widget_id scroll_id = widget_key("settings-page");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, content, page_height);

    const rect page{
        .x = content.x,
        .y = content.y - offset,
        .w = engine::ui::widget_detail::scroll_content_width(content,
                                                             page_height),
        .h = content.h,
    };

    switch (state.tab) {
    case 1:
        settings_local::draw_audio(game, page);
        break;

    case 2:
        settings_local::draw_game(game, state, page, panels);
        break;

    default:
        settings_local::draw_video(game, state, page, panels);
        break;
    }

    frame.scrolling().scroll_area_end(
        scroll_id, content, {.content_height = page_height, .offset = offset},
        1.0F);

    if (state.tab_fade < 1.0F) {
        frame.surfaces().draw().fill(
            content, theme::backdrop.with_alpha(static_cast<std::uint8_t>(
                         (1.0F - state.tab_fade) * 255.0F)));
    }
}
} // namespace manotete::game::ui
