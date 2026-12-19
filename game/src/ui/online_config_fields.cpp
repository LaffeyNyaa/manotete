#include "manotete/game/ui/online_config_fields.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui::online_config_fields {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_key;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

/// Parameters of one voice operation; the worker owns its copy so no job object
/// has to outlive it.
struct voice_call {
    std::string api_key;
    std::string voice_id;
    bool delete_operation = false;
    bool delete_all_operation = false;
    std::string_view screen;
    std::uint64_t session = 0;

    /// Set when the worker died before posting its completion, so the dropped
    /// job is at least recorded on the call that outlives it.
    bool dropped = false;
};

/// Result of one finished voice operation, handed back to the opening of the
/// screen that queued it.
struct voice_completion {
    std::string_view screen;
    std::uint64_t session = 0;
    bool delete_operation = false;
    bool ok = false;
    std::vector<std::string> voice_ids;
};

/// Handoffs between a finished voice worker and the screen that queued it; the
/// worker runs on a background task, so the queue needs its own lock.
struct voice_completion_queue {
    void post(voice_completion completion) {
        const std::scoped_lock lock(mutex);
        completions.push_back(std::move(completion));
    }

    std::vector<voice_completion> take(std::string_view screen) {
        std::vector<voice_completion> taken;

        const std::scoped_lock lock(mutex);

        for (std::size_t index = 0; index < completions.size();) {
            if (completions.at(index).screen == screen) {
                taken.push_back(std::move(completions.at(index)));

                completions.erase(completions.begin() +
                                  static_cast<std::ptrdiff_t>(index));
            } else {
                ++index;
            }
        }

        return taken;
    }

    std::mutex mutex;
    std::vector<voice_completion> completions;
};

voice_completion_queue &completion_queue() {
    static voice_completion_queue instance;
    return instance;
}

void post_completion(voice_completion completion) {
    completion_queue().post(std::move(completion));
}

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

void show_voice_error(core::state &game, std::string_view key) {
    show_error(game, std::string(i18n::tr(i18n::key::errVoiceOperation)),
               std::string(i18n::tr(key)));
}

void run_voice_job(const voice_call &call) {
    voice_completion completion;

    completion.screen = call.screen;
    completion.session = call.session;
    completion.delete_operation = call.delete_operation;

    try {
        engine::online::dashscope_client client;

        if (call.delete_operation && call.delete_all_operation) {
            std::vector<engine::online::dashscope_voice_entry> entries =
                client.voice_list(call.api_key, "");

            for (const engine::online::dashscope_voice_entry &entry : entries) {
                client.voice_delete(call.api_key, entry.voice_id);
            }
        } else if (call.delete_operation) {
            client.voice_delete(call.api_key, call.voice_id);
        } else {
            std::vector<engine::online::dashscope_voice_entry> entries =
                client.voice_list(call.api_key, "");

            completion.voice_ids.reserve(entries.size());

            std::ranges::transform(
                entries, std::back_inserter(completion.voice_ids),
                [](engine::online::dashscope_voice_entry &entry) {
                    return std::move(entry.voice_id);
                });
        }

        completion.ok = true;
    } catch (const std::exception &) {
        completion.ok = false;
    }

    post_completion(std::move(completion));
}

void submit_voice_job(core::state &game, voices value, voice_call call,
                      std::string_view failure_key) {
    auto job = std::make_unique<online_voice_job>();

    job->api_key = std::move(call.api_key);
    job->voice_id = std::move(call.voice_id);
    job->delete_operation = call.delete_operation;
    job->delete_all_operation = call.delete_all_operation;
    job->wanted = true;

    value.jobs->push_back(std::move(job));

    call.api_key = value.jobs->back()->api_key;
    call.voice_id = value.jobs->back()->voice_id;

    engine::core::task_pool *pool = game.online_tasks.get();

    // The worker carries the call inside a shared_ptr, because copying the
    // strings of `call` into the task's std::function would be an allocation
    // that no catch can cover once the task is queued.
    const std::shared_ptr<voice_call> pending = std::make_shared<voice_call>();
    pending->screen = call.screen;
    pending->session = call.session;
    pending->api_key = call.api_key;
    pending->voice_id = call.voice_id;
    pending->delete_operation = call.delete_operation;
    pending->delete_all_operation = call.delete_all_operation;

    if (pool != nullptr && pool->submit({
                               .work =
                                   [pending] {
                                       try {
                                           run_voice_job(*pending);
                                       } catch (const std::exception &) {
                                           // The completion never reaches
                                           // the screen, so the job is
                                           // dropped instead of applying
                                           // a half-built result; the
                                           // catch body stays trivial so
                                           // nothing throws from it.
                                           pending->dropped = true;
                                       }
                                   },
                               .discard = [] {},
                           })) {
        return;
    }

    value.jobs->pop_back();
    show_voice_error(game, failure_key);
}

void queue_list(core::state &game, voices value) {
    submit_voice_job(game, value,
                     {
                         .api_key = (*value.api_key),
                         .voice_id = "",
                         .delete_operation = false,
                         .delete_all_operation = false,
                         .screen = value.screen,
                         .session = value.session,
                     },
                     i18n::key::roomClonedVoiceListFailed);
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
    const std::string_view language = i18n::language();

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

form_draw draw_form(frame_state &frame, const labels &options, stage which,
                    form value, const rect &content, float top,
                    trailing_space model_trailing, float opacity) {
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

    field_label(frame,
                {
                    .x = provider_row.label.x,
                    .y = top,
                    .w = provider_row.label.w,
                    .h = engine::ui::row_height,
                },
                i18n::tr(provider_label_key(which)), opacity);

    if (!providers.empty() &&
        engine::ui::dropdown_button(
            frame, provider_id(which), provider_row.control,
            providers.at(static_cast<std::size_t>((*value.provider_index))),
            (*value.provider_open), true, opacity)) {
        *value.model_open = false;
        drawn.result.provider_pressed = true;
    }

    field_label(frame,
                {
                    .x = model_row.label.x,
                    .y = model_top,
                    .w = model_row.label.w,
                    .h = engine::ui::row_height,
                },
                i18n::tr(model_label_key(which)), opacity);

    if (!models.empty() &&
        engine::ui::dropdown_button(
            frame, model_id(which), model_control,
            models.at(static_cast<std::size_t>((*value.model_index))),
            (*value.model_open), true, opacity)) {
        *value.provider_open = false;
        drawn.result.model_pressed = true;
    }

    field_label(frame,
                {
                    .x = key_row.label.x,
                    .y = key_top,
                    .w = key_row.label.w,
                    .h = engine::ui::row_height,
                },
                i18n::tr(key_label_key(which)), opacity);

    const engine::ui::text_input_result typed = password_field(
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
form_result draw_panels(frame_state &frame, const labels &options, stage which,
                        form value, const rect &content, float top,
                        trailing_space model_trailing, float opacity) {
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
        dropdown_animated(frame, provider_id(which), provider_row.control,
                          providers, provider, opacity)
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
        dropdown_animated(frame, model_id(which), model_control, models, model,
                          opacity)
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

void reload(core::state &game, voices value, const std::string &key) {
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

    queue_list(game, value);
}

void remove(core::state &game, voices value, std::size_t index) {
    if (!value.jobs->empty() || index >= value.ids->size()) {
        return;
    }

    submit_voice_job(game, value,
                     {
                         .api_key = (*value.api_key),
                         .voice_id = value.ids->at(index),
                         .delete_operation = true,
                         .delete_all_operation = false,
                         .screen = value.screen,
                         .session = value.session,
                     },
                     i18n::key::roomClonedVoiceDeleteFailed);
}

void remove_all(core::state &game, voices value) {
    if (!value.jobs->empty() || value.ids->empty()) {
        return;
    }

    submit_voice_job(game, value,
                     {
                         .api_key = (*value.api_key),
                         .voice_id = "",
                         .delete_operation = true,
                         .delete_all_operation = true,
                         .screen = value.screen,
                         .session = value.session,
                     },
                     i18n::key::roomClonedVoiceDeleteFailed);
}

void cancel(voices value) {
    for (std::unique_ptr<online_voice_job> &job : (*value.jobs)) {
        job->wanted = false;
    }
}

std::vector<voice_completion> take_completions(std::string_view screen) {
    return completion_queue().take(screen);
}

void poll(core::state &game, voices value, bool active) {
    engine::core::task_pool *pool = game.online_tasks.get();

    while (pool != nullptr && pool->poll()) {
    }

    const std::vector<voice_completion> finished =
        take_completions(value.screen);

    for (const voice_completion &completion : finished) {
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
                queue_list(game, value);
            } else {
                show_voice_error(game, i18n::key::roomClonedVoiceDeleteFailed);
            }

            continue;
        }

        if (completion.ok) {
            *value.ids = completion.voice_ids;
        } else {
            show_voice_error(game, i18n::key::roomClonedVoiceListFailed);
        }
    }
}

void draw_voice_list(frame_state &frame, core::state &game, voices value,
                     voice_list_names names, const rect &box, float opacity) {
    const float alpha = std::clamp(opacity, 0.0F, 1.0F);
    const float rows_height = list_height(value.ids->size());

    const engine::ui::widget_id scroll_id = widget_key(names.scroll);

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, box, rows_height);

    if (value.ids->empty()) {
        field_label(
            frame,
            {.x = box.x, .y = box.y, .w = box.w, .h = voice_empty_height},
            i18n::tr(fetching(value) ? i18n::key::roomClonedVoicesFetching
                                     : i18n::key::roomClonedVoicesEmpty),
            alpha);

        engine::ui::scroll_area_end(
            frame, scroll_id, box,
            {.content_height = rows_height, .offset = offset}, alpha);

        return;
    }

    const std::string_view delete_text = i18n::tr(i18n::key::commonDelete);

    const engine::ui::text_style delete_style =
        engine::ui::make_text_style(theme::small_size, theme::body_text,
                                    text_align::Center, engine::ui::row_height);

    const float delete_width = frame.text->measure(delete_text, delete_style) +
                               ((voice_delete_padding + theme::stroke) * 2.0F);

    const engine::ui::text_style voice_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(alpha),
        text_align::Left, voice_row_height);

    // A visible bar owns the strip at the view's right edge, so rows stop
    // short of it: a clipped Delete would sit under the thumb and press it.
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

        // The voice row lights as a band though no widget owns the whole row,
        // so the share eases on its own state slot like every other band.
        engine::ui::widget_state &band =
            frame.state(widget_key("voice-row", index));

        frame.approach(band.hover,
                       engine::ui::glide{
                           .target = frame.hot(row) ? 1.0F : 0.0F,
                           .speed = engine::ui::widget_detail::hover_speed,
                       });

        if (band.hover > 0.004F) {
            frame.draw->fill(
                row, theme::control_hover.scaled_alpha(alpha * band.hover));
        }

        frame.text->draw(
            *frame.draw, value.ids->at(index),
            {.x = row.x, .y = row.y, .w = row.w, .h = voice_row_height},
            voice_style);

        const rect delete_box{
            .x = row.right() - delete_width,
            .y = row.y + ((voice_row_height - 26.0F) * 0.5F),
            .w = delete_width,
            .h = 26.0F,
        };

        if (engine::ui::button(frame, widget_key(names.remove, index),
                               delete_box, delete_text, style)) {
            removed = index;
        }
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, box,
        {.content_height = rows_height, .offset = offset}, alpha);

    if (removed.has_value()) {
        remove(game, value, *removed);
    }
}
} // namespace manotete::game::ui::online_config_fields
