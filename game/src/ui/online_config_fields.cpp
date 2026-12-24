#include "manotete/game/ui/online_config_fields.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/online_config_voices.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui::online_config_fields {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_key;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

engine::ui::widget_id provider_id(stage which) {
    if (which == stage::Tts) {
        return widget_key("online-tts-provider");
    }

    if (which == stage::Mt) {
        return widget_key("online-mt-provider");
    }

    return widget_key("online-bots-provider");
}

engine::ui::widget_id model_id(stage which) {
    if (which == stage::Tts) {
        return widget_key("online-tts-model");
    }

    if (which == stage::Mt) {
        return widget_key("online-mt-model");
    }

    return widget_key("online-bots-model");
}

rect model_box(const rect &content, float top, trailing_space model_trailing) {
    const row_boxes row =
        split_row(content, top + row_gap + engine::ui::row_height);

    rect box = row.control;
    box.w -= model_trailing.value;

    return box;
}

/// The label ids of the provider, model and key rows of one stage; the chat
/// stage labels them with its own chat keys.
/// @param which Discriminator selecting the measured variant.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
std::string_view provider_label_key(stage which) {
    if (which == stage::Tts) {
        return i18n::key::roomOnlineTtsProvider;
    }

    if (which == stage::Mt) {
        return i18n::key::roomOnlineMtProvider;
    }

    return i18n::key::roomOnlineChatProvider;
}

std::string_view model_label_key(stage which) {
    if (which == stage::Tts) {
        return i18n::key::roomOnlineTtsModel;
    }

    if (which == stage::Mt) {
        return i18n::key::roomOnlineMtModel;
    }

    return i18n::key::roomOnlineChatModel;
}

std::string_view key_label_key(stage which) {
    if (which == stage::Tts) {
        return i18n::key::roomOnlineTtsKey;
    }

    if (which == stage::Mt) {
        return i18n::key::roomOnlineMtKey;
    }

    return i18n::key::roomOnlineChatKey;
}
} // namespace

const std::vector<std::string> &providers_of(const labels &options,
                                             stage which) {
    if (which == stage::Tts) {
        return (*options.tts_providers);
    }

    if (which == stage::Mt) {
        return (*options.mt_providers);
    }

    return (*options.bots_providers);
}

engine::ui::widget_id key_id(stage which) {
    if (which == stage::Tts) {
        return widget_key("online-tts-key");
    }

    if (which == stage::Mt) {
        return widget_key("online-mt-key");
    }

    return widget_key("online-bots-key");
}

void sync_labels(labels value) {
    const std::string_view language = i18n::locale::language();

    if ((*value.language) == language) {
        return;
    }

    value.language->assign(language);

    *value.tts_providers = {
        std::string(i18n::tr(i18n::key::roomOnlineProviderDashscope)),
        std::string(i18n::tr(i18n::key::roomOnlineProviderFishAudio)),
    };

    *value.mt_providers = {
        std::string(i18n::tr(i18n::key::roomOnlineProviderDashscope)),
        std::string(i18n::tr(i18n::key::roomOnlineProviderTokenhub)),
    };

    *value.bots_providers = {
        std::string(i18n::tr(i18n::key::roomOnlineProviderDashscope)),
        std::string(i18n::tr(i18n::key::roomOnlineProviderTokenhub)),
        std::string(i18n::tr(i18n::key::roomOnlineProviderDeepseek)),
    };
}

form_draw online_config_fields_helpers::draw_form(
    frame &frame, const labels &options, stage which, form value,
    const rect &content, float top, trailing_space model_trailing,
    float opacity) {
    const std::vector<std::string> &providers = providers_of(options, which);

    if (!providers.empty()) {
        *value.provider_index = std::clamp(
            (*value.provider_index), 0, static_cast<int>(providers.size()) - 1);
    }

    const std::vector<std::string> models =
        model_ids(which, (*value.provider_index));

    if (!models.empty()) {
        *value.model_index = std::clamp((*value.model_index), 0,
                                        static_cast<int>(models.size()) - 1);
    }

    form_draw drawn;

    const row_boxes provider_row = split_row(content, top);
    const float model_top = top + row_gap + engine::ui::row_height;
    const row_boxes model_row = split_row(content, model_top);
    const float key_top = top + ((row_gap + engine::ui::row_height) * 2.0F);
    const row_boxes key_row = split_row(content, key_top);

    drawn.provider_box = provider_row.control;

    const rect model_control = model_box(content, top, model_trailing);

    drawn.model_box = model_control;

    // The dropdown panels of either row open last, over the other rows, so
    // every control of this form must ignore the click that picks an option.
    panel_block covered(frame);

    covered.cover((*value.provider_open), provider_row.control,
                  providers.size());

    covered.cover((*value.model_open), model_control, models.size());

    screen_helpers::field_label(frame,
                                {
                                    .x = provider_row.label.x,
                                    .y = top,
                                    .w = provider_row.label.w,
                                    .h = engine::ui::row_height,
                                },
                                i18n::tr(provider_label_key(which)), opacity);

    if (!providers.empty() &&
        frame.dropdowns().dropdown_button(
            provider_id(which), provider_row.control,
            providers.at(static_cast<std::size_t>((*value.provider_index))),
            (*value.provider_open), true, opacity)) {
        *value.model_open = false;
        drawn.result.provider_pressed = true;
    }

    screen_helpers::field_label(frame,
                                {
                                    .x = model_row.label.x,
                                    .y = model_top,
                                    .w = model_row.label.w,
                                    .h = engine::ui::row_height,
                                },
                                i18n::tr(model_label_key(which)), opacity);

    if (!models.empty() &&
        frame.dropdowns().dropdown_button(
            model_id(which), model_control,
            models.at(static_cast<std::size_t>((*value.model_index))),
            (*value.model_open), true, opacity)) {
        *value.provider_open = false;
        drawn.result.model_pressed = true;
    }

    screen_helpers::field_label(frame,
                                {
                                    .x = key_row.label.x,
                                    .y = key_top,
                                    .w = key_row.label.w,
                                    .h = engine::ui::row_height,
                                },
                                i18n::tr(key_label_key(which)), opacity);

    const engine::ui::text_input_result typed = form_helpers::password_field(
        frame, key_id(which), key_row.control, (*value.key), 0, opacity);

    drawn.result.key_changed = typed.changed;
    drawn.bottom = key_top + engine::ui::row_height;

    return drawn;
}

/// The panels of the two dropdowns run in a separate pass from the form's
/// buttons — the modal body draws the rows first and the panels last, over
/// every other control — and a press on one button must close the other field
/// before either panel animates. `dropdown_field` composites one button with
/// its own panel in a single call, so this pair keeps the raw
/// `dropdown_animated` split across `draw_form` and `draw_panels`.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param options Read-only labels borrowed for the call.
/// @param which Discriminator selecting the measured variant.
/// @param value Value read from the parsed structure without taking ownership.
/// @param content Inner content rectangle, excluding panel padding.
/// @param top Top edge in logical pixels.
/// @param model_trailing Borrowed trailing_space supplied by the caller.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when allocating state or buffers.
form_result online_config_fields_helpers::draw_panels(
    frame &frame, const labels &options, stage which, form value,
    const rect &content, float top, trailing_space model_trailing,
    float opacity) {
    const std::vector<std::string> &providers = providers_of(options, which);

    const std::vector<std::string> models =
        model_ids(which, (*value.provider_index));

    const row_boxes provider_row = split_row(content, top);
    const rect model_control = model_box(content, top, model_trailing);

    form_result result;
    const int previous_provider = (*value.provider_index);

    dropdown_state provider{
        .open = (*value.provider_open),
        .selected = static_cast<std::size_t>(*value.provider_index),
    };

    result.provider_picked =
        form_helpers::dropdown_animated(frame, provider_id(which),
                                        provider_row.control, providers,
                                        provider, opacity)
            .has_value();

    *value.provider_open = provider.open;
    *value.provider_index = static_cast<int>(provider.selected.value_or(0));

    if (result.provider_picked) {
        if ((*value.provider_index) != previous_provider) {
            *value.model_index = 0;
            *value.model_open = false;
            value.key->clear();
        }

        return result;
    }

    dropdown_state model{
        .open = (*value.model_open),
        .selected = static_cast<std::size_t>(*value.model_index),
    };

    result.model_picked =
        form_helpers::dropdown_animated(frame, model_id(which), model_control,
                                        models, model, opacity)
            .has_value();

    *value.model_open = model.open;
    *value.model_index = static_cast<int>(model.selected.value_or(0));

    return result;
}

bool busy(const voices &value) { return !value.jobs->empty(); }

bool fetching(const voices &value) {
    return value.ids->empty() && !value.jobs->empty() &&
           !value.jobs->front()->delete_operation;
}

float list_height(std::size_t count) {
    return count == 0 ? voice_empty_height
                      : static_cast<float>(count) * voice_row_pitch;
}
} // namespace manotete::game::ui::online_config_fields

namespace manotete::game::ui {
void ui::lobby_host::reload(online_config_fields::voices value,
                            const std::string &key) const {
    core::game &game = owner();
    using namespace manotete::game::ui::online_config_fields;

    const std::string resolved = engine::online::resolve_api_key({
        .provider = engine::online::dashscope_provider_id,
        .key = key,
    });

    if (resolved != (*value.api_key)) {
        value.ids->clear();
    }

    *value.api_key = resolved;

    if (value.api_key->empty()) {
        return;
    }

    game.lobby_ui().queue_list(value);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::online_config_fields {

} // namespace manotete::game::ui::online_config_fields

namespace manotete::game::ui {
void ui::lobby_host::remove(online_config_fields::voices value,
                            std::size_t index) const {
    core::game &game = owner();
    using namespace manotete::game::ui::online_config_fields;

    if (!value.jobs->empty() || index >= value.ids->size()) {
        return;
    }

    game.lobby_ui().queue_delete(value, value.ids->at(index));
}
} // namespace manotete::game::ui

namespace manotete::game::ui::online_config_fields {

} // namespace manotete::game::ui::online_config_fields

namespace manotete::game::ui {
void ui::lobby_host::remove_all(online_config_fields::voices value) const {
    core::game &game = owner();
    using namespace manotete::game::ui::online_config_fields;

    if (!value.jobs->empty() || value.ids->empty()) {
        return;
    }

    game.lobby_ui().queue_delete_all(value);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::online_config_fields {
void cancel(voices value) {
    for (std::unique_ptr<online_voice_job> &job : (*value.jobs)) {
        job->wanted = false;
    }
}
} // namespace manotete::game::ui::online_config_fields

namespace manotete::game::ui {
void ui::lobby_host::poll(online_config_fields::voices value,
                          bool active) const {
    core::game &game = owner();
    using namespace manotete::game::ui::online_config_fields;
    engine::core::task_pool *pool = game.online_tasks();

    while (pool != nullptr && pool->poll()) {
    }

    const std::vector<voices_detail::voice_completion> finished =
        voices_detail::take_completions(value.screen);

    for (const voices_detail::voice_completion &completion : finished) {
        if (completion.session != value.session) {
            continue;
        }

        if (value.jobs->empty()) {
            break;
        }

        const bool wanted = value.jobs->front()->wanted;

        value.jobs->erase(value.jobs->begin());

        if (!wanted || !active) {
            continue;
        }

        if (completion.delete_operation) {
            if (completion.ok) {
                game.lobby_ui().queue_list(value);
            } else {
                game.lobby_ui().show_error(
                    i18n::key::roomClonedVoiceDeleteFailed);
            }

            continue;
        }

        if (completion.ok) {
            *value.ids = completion.voice_ids;
        } else {
            game.lobby_ui().show_error(i18n::key::roomClonedVoiceListFailed);
        }
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::online_config_fields {
/// The scroll offset and fade of the voice rows, bundled so the two adjacent
/// floats cannot trade places at a call site.
struct voice_row_layout {
    float offset;
    float alpha;
};

void draw_voice_rows(frame &frame, core::game &game, voices value,
                     voice_list_names names, const rect &box,
                     const voice_row_layout &layout) {
    const float offset = layout.offset;
    const float alpha = layout.alpha;
    const float rows_height = list_height(value.ids->size());
    const std::string_view delete_text = i18n::tr(i18n::key::commonDelete);

    const engine::ui::text_style delete_style =
        engine::ui::make_text_style(theme::small_size, theme::body_text,
                                    text_align::Center, engine::ui::row_height);

    const float delete_width =
        frame.surfaces().text().measure(delete_text, delete_style) +
        ((voice_delete_padding + theme::stroke) * 2.0F);

    const engine::ui::text_style voice_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(alpha),
        text_align::Left, voice_row_height);

    const float row_width =
        engine::ui::widget_detail::scroll_content_width(box, rows_height);

    engine::ui::button_style style;
    style.disabled = busy(value);
    style.font_size = theme::small_size;
    style.alpha = alpha;
    std::optional<std::size_t> removed;

    for (std::size_t index = 0; index < value.ids->size(); ++index) {
        const rect row{
            .x = box.x,
            .y = box.y - offset + (voice_row_pitch * static_cast<float>(index)),
            .w = row_width,
            .h = voice_row_height,
        };

        if (row.bottom() < box.y || row.y > box.bottom()) {
            continue;
        }

        engine::ui::widget_state &band =
            frame.state(widget_key("voice-row", index));

        frame.approach(band.hover,
                       engine::ui::glide{
                           .target = frame.hot(row) ? 1.0F : 0.0F,
                           .speed = engine::ui::widget_detail::hover_speed,
                       });

        if (band.hover > 0.004F) {
            frame.surfaces().draw().fill(
                row, theme::control_hover.scaled_alpha(alpha * band.hover));
        }

        frame.surfaces().text().draw(
            frame.surfaces().draw(), value.ids->at(index),
            {.x = row.x, .y = row.y, .w = row.w, .h = voice_row_height},
            voice_style);

        const rect delete_box{
            .x = row.right() - delete_width,
            .y = row.y + ((voice_row_height - 26.0F) * 0.5F),
            .w = delete_width,
            .h = 26.0F,
        };

        if (frame.buttons().button(widget_key(names.remove, index), delete_box,
                                   delete_text, style)) {
            removed = index;
        }
    }

    if (removed.has_value()) {
        game.lobby_ui().remove(value, *removed);
    }
}

void online_config_fields_helpers::draw_voice_list(
    frame &frame, core::game &game, voices value, voice_list_names names,
    const rect &box, float opacity) {
    const float alpha = std::clamp(opacity, 0.0F, 1.0F);
    const float rows_height = list_height(value.ids->size());
    const engine::ui::widget_id scroll_id = widget_key(names.scroll);

    const float offset =
        frame.scrolling().scroll_area(scroll_id, box, rows_height);

    if (value.ids->empty()) {
        screen_helpers::field_label(
            frame,
            {.x = box.x, .y = box.y, .w = box.w, .h = voice_empty_height},
            i18n::tr(fetching(value) ? i18n::key::roomClonedVoicesFetching
                                     : i18n::key::roomClonedVoicesEmpty),
            alpha);

        frame.scrolling().scroll_area_end(
            scroll_id, box, {.content_height = rows_height, .offset = offset},
            alpha);

        return;
    }

    draw_voice_rows(frame, game, value, names, box,
                    {.offset = offset, .alpha = alpha});

    frame.scrolling().scroll_area_end(
        scroll_id, box, {.content_height = rows_height, .offset = offset},
        alpha);
}
} // namespace manotete::game::ui::online_config_fields
