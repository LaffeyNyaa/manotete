#include "manotete/game/ui/script_voice_panel.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <numeric>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/script_voice_eligibility.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
using engine::ui::corners;
using engine::ui::row_height;

constexpr float online_check_size = 24.0f;
constexpr float online_row_gap = 10.0f;

constexpr float online_row_height =
    online_check_size + 6.0f + row_height + online_row_gap;

constexpr float tone_label_column = 56.0f;
constexpr float tone_label_gap = 8.0f;
constexpr float tone_row_gap = 9.0f;
constexpr float tone_arrow_margin = 2.0f;

constexpr float voice_button_gap = 8.0f;

/** One generation button plus the gap below it. The measured height of the
    block is this step times the button count, so a button added to the drawing
    changes the scroll height through the numbers the cursor steps with. */
constexpr float voice_button_step = row_height + voice_button_gap;

constexpr float voice_button_rows = 4.0f;

/** The language readout is not a full row: it is a caption line plus the
    spacing that separates it from the tone row, kept as one band because the
    tone row can be absent while this spacing stays. */
constexpr float language_line_height = 22.0f;

constexpr float language_line_gap = 12.0f;
constexpr float language_section_gap = 9.0f;

constexpr float language_band_height =
    language_line_height + language_line_gap + language_section_gap;

struct online_row_fit {
    int label_size = 11;
    int caption_size = 11;
    float label_width = 0.0f;
    float caption_width = 0.0f;
};

struct button_fit {
    int size = 11;
    float width = 0.0f;
};

/** What one online row measures: its name and caption against the row width at
    the current alpha. Bundled so the two labels and the two numbers cannot
    trade places. */
struct online_row_inputs {
    std::string_view label;
    std::string_view caption;
    float width = 0.0f;
    float alpha = 0.0f;
};

/** The widget ids of one online row, bundled so the checkbox and the config
    button of a row can never be handed over in each other's place. */
struct online_row_ids {
    widget_id check = 0;
    widget_id config = 0;
};

online_row_fit fit_online_row(frame_state &frame,
                              const online_row_inputs &inputs) {
    const std::string_view label = inputs.label;
    const std::string_view caption = inputs.caption;
    const float width = inputs.width;
    const float alpha = inputs.alpha;

    for (int size = 15; size >= 11; --size) {
        const int caption_size = std::max(11, size - 2);

        const float label_width = frame.text->measure(
            label, engine::ui::make_text_style(
                       size, engine::ui::theme::body_text.scaled_alpha(alpha),
                       text_align::Right, online_check_size));

        const float caption_width = frame.text->measure(
            caption,
            engine::ui::make_text_style(
                caption_size, engine::ui::theme::secondary.scaled_alpha(alpha),
                text_align::Left, online_check_size));

        if (online_check_size + 16.0f + label_width + caption_width <= width) {
            return {
                .label_size = size,
                .caption_size = caption_size,
                .label_width = label_width,
                .caption_width = caption_width,
            };
        }
    }

    online_row_fit fit;

    fit.label_width = frame.text->measure(
        label,
        engine::ui::make_text_style(
            fit.label_size, engine::ui::theme::body_text.scaled_alpha(alpha),
            text_align::Right, online_check_size));

    fit.caption_width = frame.text->measure(
        caption,
        engine::ui::make_text_style(
            fit.caption_size, engine::ui::theme::secondary.scaled_alpha(alpha),
            text_align::Left, online_check_size));

    return fit;
}

/** Both online rows draw the same config button in the same column width, so
    its label is measured once per frame instead of twice. */
button_fit fit_config_button(frame_state &frame, std::string_view label,
                             float width) {
    for (int size = 16; size > 11; --size) {
        const float measured =
            button_width(frame, label, {.size = size, .padding = 8.0f});

        if (measured <= width) {
            return {.size = size, .width = measured};
        }
    }

    return {
        .size = 11,
        .width = std::min(
            width, button_width(frame, label, {.size = 11, .padding = 8.0f})),
    };
}

void draw_online_row(frame_state &frame, core::state &game, float alpha,
                     online_api_state &online, const rect &content, float top,
                     online_config_dialog dialog, std::string_view label,
                     const online_row_ids &ids, const button_fit &config,
                     std::string_view config_label) {
    const widget_id check_id = ids.check;
    const widget_id config_id = ids.config;

    const std::string_view caption =
        engine::i18n::tr(engine::i18n::key::scriptVoiceOnline);

    const online_row_fit fit = fit_online_row(frame, {
                                                         .label = label,
                                                         .caption = caption,
                                                         .width = content.w,
                                                         .alpha = alpha,
                                                     });

    const rect check_box{
        .x = content.x,
        .y = top,
        .w = online_check_size,
        .h = online_check_size,
    };

    const bool checked = online_api_dialog::online_checked(game, dialog);
    const bool enabled = online_api_dialog::online_switch_enabled(game, dialog);

    if (engine::ui::checkbox(frame, check_id, check_box, checked, enabled,
                             alpha) != checked) {
        online_api_dialog::toggle_online(game, dialog);
    }

    frame.text->draw(*frame.draw, caption,
                     {
                         .x = check_box.right() + 8.0f,
                         .y = top,
                         .w = fit.caption_width,
                         .h = online_check_size,
                     },
                     engine::ui::make_text_style(
                         fit.caption_size,
                         engine::ui::theme::secondary.scaled_alpha(alpha),
                         text_align::Left, online_check_size));

    frame.text->draw(*frame.draw, label,
                     {
                         .x = content.right() - fit.label_width,
                         .y = top,
                         .w = fit.label_width,
                         .h = online_check_size,
                     },
                     engine::ui::make_text_style(
                         fit.label_size,
                         engine::ui::theme::body_text.scaled_alpha(alpha),
                         text_align::Right, online_check_size));

    const rect config_box{
        .x = content.right() - config.width,
        .y = top + online_check_size + 6.0f,
        .w = config.width,
        .h = row_height,
    };

    if (chrome_button(frame, config_id, config_box, config_label, alpha, false,
                      false, checked, config.size)) {
        online_api_dialog::open_config(game, online, dialog);
    }
}

void draw_online_rows(frame_state &frame, core::state &game, float alpha,
                      script_state &state, const rect &content, float top) {
    const std::string_view config_label =
        engine::i18n::tr(engine::i18n::key::roomConfigureOnlineApi);

    const button_fit config = fit_config_button(frame, config_label, content.w);

    draw_online_row(frame, game, alpha, state.online_api, content, top,
                    online_config_dialog::Mt,
                    engine::i18n::tr(engine::i18n::key::roomOnlineMtModel),
                    {
                        .check = widget_key("voice-online-mt"),
                        .config = widget_key("voice-config-online-mt"),
                    },
                    config, config_label);

    draw_online_row(frame, game, alpha, state.online_api, content,
                    top + online_row_height, online_config_dialog::Tts,
                    engine::i18n::tr(engine::i18n::key::roomOnlineTtsModel),
                    {
                        .check = widget_key("voice-online-tts"),
                        .config = widget_key("voice-config-online-tts"),
                    },
                    config, config_label);
}

/** The language the selected line's speaker synthesizes in, resolved through
    the same speaker rule the generate buttons use. */
std::string_view speaker_language(const core::state &game,
                                  const data::script_line *line) {
    if (line == nullptr) {
        return engine::i18n::tr(engine::i18n::key::scriptNone);
    }

    const data::character *character =
        script_voice::speaker_character(game, *line);

    if (character == nullptr) {
        return engine::i18n::tr(engine::i18n::key::scriptNone);
    }

    const std::string_view label = data::tts_label(character->speech_language);

    return label.empty() ? engine::i18n::tr(engine::i18n::key::scriptNone)
                         : label;
}

void draw_voice_buttons(core::state &game, frame_state &frame,
                        script_state &state, data::script_line *line,
                        const rect &content, float top, float alpha) {
    const bool busy = state.voice_busy;
    const bool has_line = line != nullptr;

    const bool can_generate =
        has_line && !busy &&
        script_voice::generatable(game, {
                                            .scene_index = state.scene_index,
                                            .line_index = state.line_index,
                                        });

    if (chrome_button(
            frame, widget_key("voice-generate"),
            {.x = content.x, .y = top, .w = content.w, .h = row_height},
            engine::i18n::tr(engine::i18n::key::scriptVoiceGenerate), alpha,
            false, false, can_generate) &&
        line != nullptr) {
        script_voice::generate(game, {
                                         .scene_index = state.scene_index,
                                         .line_index = state.line_index,
                                     });
    }

    top += voice_button_step;

    const bool can_generate_all = !busy && script_voice::any_generatable(game);

    if (chrome_button(
            frame, widget_key("voice-generate-all"),
            {.x = content.x, .y = top, .w = content.w, .h = row_height},
            engine::i18n::tr(engine::i18n::key::scriptVoiceGenerateAll), alpha,
            false, false, can_generate_all)) {
        script_voice::generate_all(game);
    }

    top += voice_button_step;

    const bool can_import =
        has_line && !busy && line->voice.empty() && !line->voice_ready;

    if (chrome_button(
            frame, widget_key("voice-import"),
            {.x = content.x, .y = top, .w = content.w, .h = row_height},
            engine::i18n::tr(engine::i18n::key::scriptVoiceImport), alpha,
            false, false, can_import)) {
        core::open_dialog(game, core::dialog_kind::ScriptVoice,
                          engine::i18n::key::filterAudio, "wav;mp3;ogg");
    }

    top += voice_button_step;

    if (chrome_button(
            frame, widget_key("voice-delete"),
            {.x = content.x, .y = top, .w = content.w, .h = row_height},
            engine::i18n::tr(engine::i18n::key::scriptVoiceDelete), alpha,
            false, false,
            has_line && !busy && line->voice_ready && !line->voice.empty()) &&
        line != nullptr) {
        script_voice::remove(game, {
                                       .scene_index = state.scene_index,
                                       .line_index = state.line_index,
                                   });
    }

    top += voice_button_step;

    draw_voice_actions(game, frame, state, alpha, content, top, line);
}

int tone_count() { return static_cast<int>(data::tts_tone::Count); }

/** The tone labels, shared with the dropdown popup and rebuilt only when the
    language changes. */
std::shared_ptr<const std::vector<std::string>>
cached_tone_options(script_state &view) {
    const auto tones = std::views::iota(0, tone_count());

    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

    key = std::accumulate(
        std::ranges::begin(tones), std::ranges::end(tones), key,
        [](std::uint64_t value, int tone) {
            return engine::core::fnv1a(
                data::tts_tone_label(static_cast<data::tts_tone>(tone)), value);
        });

    if (view.tone_options == nullptr || view.tone_options_key != key) {
        std::vector<std::string> options;

        options.reserve(static_cast<std::size_t>(tone_count()));

        std::ranges::transform(
            tones, std::back_inserter(options), [](int tone) {
                return std::string(
                    data::tts_tone_label(static_cast<data::tts_tone>(tone)));
            });

        view.tone_options = std::make_shared<const std::vector<std::string>>(
            std::move(options));

        view.tone_options_key = key;
    }

    return view.tone_options;
}

/** Whether the configured online speech model accepts a tone; speech always
    comes from that model now. */
bool tone_supported(const core::state &game) {
    return assets::tts_supports_tone({
        .provider = game.settings.online_tts_provider,
        .model = game.settings.online_tts_model,
    });
}

/** The vertical bands the voice panel stacks, in draw order. The scroll height
    is their sum and the drawing cursor steps by these same fields, so a row the
    panel draws is necessarily inside the region it was measured into. */
struct voice_bands {
    float header = 0.0f;
    float online = 0.0f;
    float language = 0.0f;
    float tone = 0.0f;
    float buttons = 0.0f;
    float actions = 0.0f;
};

voice_bands measure_voice_bands(const core::state &game) {
    return {
        .header =
            section_margin_top + section_line_height + section_margin_bottom,
        .online = online_row_height * 2.0f,
        .language = language_band_height,
        .tone = tone_supported(game) ? row_height + tone_row_gap : 0.0f,
        .buttons = voice_button_step * voice_button_rows,
        .actions = voice_actions_height(),
    };
}

/** The whole voice column: the scroll region has to know how tall its content
    is before it clips and draws it. The last band ends at its status line, so
    the panel padding is needed on both ends or that line touches the border
    when the panel is scrolled all the way out. */
float voice_content_height(const voice_bands &bands) {
    return (panel_padding_y * 2.0f) + bands.header + bands.online +
           bands.language + bands.tone + bands.buttons + bands.actions;
}

void draw_tone_row(core::state &game, frame_state &frame, const rect &view,
                   script_state &state, data::script_line *line,
                   const rect &content, float top, float alpha) {
    const float dropdown_x = content.x + tone_label_column + tone_label_gap;
    const float dropdown_width = content.right() - dropdown_x;

    const rect value_box{
        .x = dropdown_x,
        .y = top,
        .w = dropdown_width,
        .h = row_height,
    };

    frame.text->draw(
        *frame.draw, engine::i18n::tr(engine::i18n::key::scriptToneLabel),
        {.x = content.x, .y = top, .w = tone_label_column, .h = row_height},
        engine::ui::make_text_style(
            16, engine::ui::theme::secondary.scaled_alpha(alpha),
            text_align::Left, row_height));

    int selected = 0;

    if (line != nullptr) {
        const int value = static_cast<int>(line->tone);
        selected = value >= 0 && value < tone_count() ? value : 0;
    }

    close_scrolled_dropdown({.view = view, .value_box = value_box},
                            state.tone_open);

    const bool tone_was = state.tone_open;

    chrome_dropdown(
        frame, widget_key("voice-tone"), value_box, cached_tone_options(state),
        selected, state.tone_open, alpha,
        [&game](int index) {
            data::script_line *current = selected_line(game);

            if (current == nullptr) {
                return;
            }
            current->tone = static_cast<data::tts_tone>(index);

            save_script(game);
        },
        line != nullptr, true,
        {
            .pad_left = 10.0f,
            .pad_right = 26.0f,
            .arrow_right = tone_arrow_margin,
        },
        &state.dropdown_area);

    if (!tone_was && state.tone_open) {
        close_dropdowns(state, &state.tone_open);
    }
}
} // namespace

void draw_right_column(core::state &game, frame_state &frame,
                       script_state &state, float alpha) {
    const rect panel = editor_right_column(frame);

    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::panel_radius);

    frame.draw->fill_rounded(
        panel, engine::ui::theme::panel.with_alpha(0xF0).scaled_alpha(alpha),
        radius);

    frame.draw->stroke(panel, engine::ui::theme::border.scaled_alpha(alpha),
                       radius, engine::ui::theme::stroke);

    const rect view = panel.inset(engine::ui::theme::stroke);

    const voice_bands bands = measure_voice_bands(game);
    const float height = voice_content_height(bands);

    const float inner_width =
        engine::ui::widget_detail::scroll_content_width(view, height) -
        (panel_padding_x * 2.0f);

    const rect content{
        .x = view.x + panel_padding_x,
        .y = view.y + panel_padding_y,
        .w = std::max(0.0f, inner_width),
        .h = 0.0f,
    };

    const float offset = engine::ui::scroll_area(
        frame, widget_key(right_scroll_name), view, height);

    data::script_line *line = selected_line(game);

    float y = content.y - offset;

    chrome_section_title(frame,
                         {
                             .x = content.x,
                             .y = y + section_margin_top - section_glyph_offset,
                             .w = content.w,
                             .h = section_height,
                         },
                         engine::i18n::tr(engine::i18n::key::scriptVoiceTitle),
                         alpha);

    y += bands.header;

    draw_online_rows(frame, game, alpha, state, content, y);

    y += bands.online;

    frame.text->draw(
        *frame.draw, speaker_language(game, line),
        {.x = content.x, .y = y, .w = content.w, .h = language_line_height},
        engine::ui::make_text_style(
            18, engine::ui::theme::secondary.scaled_alpha(alpha),
            text_align::Left, language_line_height));

    y += bands.language;

    if (bands.tone > 0.0f) {
        draw_tone_row(game, frame, view, state, line, content, y, alpha);
        y += bands.tone;
    } else {
        state.tone_open = false;
    }

    draw_voice_buttons(game, frame, state, line, content, y, alpha);

    engine::ui::scroll_area_end(frame, widget_key(right_scroll_name), view,
                                {.content_height = height, .offset = offset},
                                alpha);
}
} // namespace manotete::game::ui::script_edit
