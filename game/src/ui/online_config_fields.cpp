#include "mano/game/ui/online_config_fields.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mano/engine/core/task.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/online/dashscope.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/ui/error_report.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"

namespace mano::game::ui::online_config_fields {

namespace {

using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_key;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

/** Parameters of one voice operation; the worker owns its copy so no job object
    has to outlive it. */
struct voice_call {
    std::string api_key;
    std::string voice_id;
    bool delete_operation = false;
    bool delete_all_operation = false;
    std::string_view screen;
    std::uint64_t session = 0;
};

/** Result of one finished voice operation, handed back to the opening of the
    screen that queued it. */
struct voice_completion {
    std::string_view screen;
    std::uint64_t session = 0;
    bool delete_operation = false;
    bool ok = false;
    std::vector<std::string> voice_ids;
};

std::mutex &completions_mutex() {
    static std::mutex value;

    return value;
}

std::vector<voice_completion> &completions() {
    static std::vector<voice_completion> value;

    return value;
}

void post_completion(voice_completion completion) {
    const std::lock_guard<std::mutex> lock(completions_mutex());

    completions().push_back(std::move(completion));
}

engine::ui::widget_id provider_id(stage which) {
    return widget_key(which == stage::Tts ? "online-tts-provider"
                                          : "online-mt-provider");
}

engine::ui::widget_id model_id(stage which) {
    return widget_key(which == stage::Tts ? "online-tts-model"
                                          : "online-mt-model");
}

void show_voice_error(core::state &game, std::string_view key) {
    show_error(game, std::string(i18n::tr(i18n::key::errVoiceOperation)),
               std::string(i18n::tr(key)));
}

void run_voice_job(voice_call call) {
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

            for (engine::online::dashscope_voice_entry &entry : entries) {
                completion.voice_ids.push_back(std::move(entry.voice_id));
            }
        }

        completion.ok = true;
    } catch (const std::exception &) {
        completion.ok = false;
    }

    post_completion(std::move(completion));
}

void submit_voice_job(core::state &game, voices value, const std::string &key,
                      std::string voice_id, bool delete_operation,
                      bool delete_all_operation, std::string_view failure_key) {
    auto job = std::make_unique<online_voice_job>();

    job->api_key = key;
    job->voice_id = std::move(voice_id);
    job->delete_operation = delete_operation;
    job->delete_all_operation = delete_all_operation;
    job->wanted = true;

    value.jobs.push_back(std::move(job));

    const voice_call call{key,
                          value.jobs.back()->voice_id,
                          delete_operation,
                          delete_all_operation,
                          value.screen,
                          value.session};

    engine::core::task_pool *pool = game.online_tasks.get();

    if (pool != nullptr &&
        pool->submit([call]() { run_voice_job(call); }, [] {})) {
        return;
    }

    value.jobs.pop_back();
    show_voice_error(game, failure_key);
}

void queue_list(core::state &game, voices value) {
    submit_voice_job(game, value, value.api_key, "", false, false,
                     i18n::key::roomClonedVoiceListFailed);
}

rect model_box(const rect &content, float top, float model_trailing) {
    const row_boxes row =
        split_row(content, top + row_gap + engine::ui::row_height);

    rect box = row.control;
    box.w -= model_trailing;

    return box;
}

} // namespace

engine::ui::widget_id key_id(stage which) {
    return widget_key(which == stage::Tts ? "online-tts-key" : "online-mt-key");
}

void sync_labels(labels value) {
    const std::string_view language = i18n::language();

    if (value.language == language) {
        return;
    }

    value.language.assign(language);

    value.tts_providers = {
        std::string(i18n::tr(i18n::key::roomOnlineProviderDashscope))};

    value.mt_providers = {
        std::string(i18n::tr(i18n::key::roomOnlineProviderDashscope)),
        std::string(i18n::tr(i18n::key::roomOnlineProviderTokenhub))};

    value.tts_models.clear();

    for (const std::string_view id : tts_model_ids) {
        value.tts_models.emplace_back(id);
    }
}

std::vector<std::string> mt_model_ids(int provider_index) {
    if (provider_index >= 0 &&
        static_cast<std::size_t>(provider_index) < std::size(mt_provider_ids) &&
        mt_provider_ids[static_cast<std::size_t>(provider_index)] ==
            engine::online::tokenhub_provider_id) {
        return {std::string(engine::online::tokenhub_mt_model_id)};
    }

    return {std::string(engine::online::dashscope_mt_model_id)};
}

int provider_index_of(stage which, std::string_view provider_id) {
    if (which == stage::Tts) {
        for (std::size_t index = 0; index < std::size(tts_provider_ids);
             ++index) {
            if (tts_provider_ids[index] == provider_id) {
                return static_cast<int>(index);
            }
        }

        return 0;
    }

    for (std::size_t index = 0; index < std::size(mt_provider_ids); ++index) {
        if (mt_provider_ids[index] == provider_id) {
            return static_cast<int>(index);
        }
    }

    return 0;
}

int model_index_of(stage which, int provider_index, std::string_view model_id) {
    if (which == stage::Tts) {
        for (std::size_t index = 0; index < std::size(tts_model_ids); ++index) {
            if (tts_model_ids[index] == model_id) {
                return static_cast<int>(index);
            }
        }

        return 0;
    }

    const std::vector<std::string> models = mt_model_ids(provider_index);

    for (std::size_t index = 0; index < models.size(); ++index) {
        if (models[index] == model_id) {
            return static_cast<int>(index);
        }
    }

    return 0;
}

std::string_view provider_id_at(stage which, int provider_index) {
    if (which == stage::Tts) {
        const int index =
            std::clamp(provider_index, 0,
                       static_cast<int>(std::size(tts_provider_ids)) - 1);

        return tts_provider_ids[static_cast<std::size_t>(index)];
    }

    const int index = std::clamp(
        provider_index, 0, static_cast<int>(std::size(mt_provider_ids)) - 1);

    return mt_provider_ids[static_cast<std::size_t>(index)];
}

std::string model_id_at(stage which, int provider_index, int model_index) {
    if (which == stage::Tts) {
        const int index = std::clamp(
            model_index, 0, static_cast<int>(std::size(tts_model_ids)) - 1);

        return std::string(tts_model_ids[static_cast<std::size_t>(index)]);
    }

    const std::vector<std::string> models = mt_model_ids(provider_index);

    if (models.empty()) {
        return {};
    }

    const int index =
        std::clamp(model_index, 0, static_cast<int>(models.size()) - 1);

    return models[static_cast<std::size_t>(index)];
}

form_draw draw_form(frame_state &frame, const labels &options, stage which,
                    form value, const rect &content, float top,
                    float model_trailing, float opacity) {
    const bool tts = which == stage::Tts;

    const std::vector<std::string> &providers =
        tts ? options.tts_providers : options.mt_providers;

    if (!providers.empty()) {
        value.provider_index = std::clamp(
            value.provider_index, 0, static_cast<int>(providers.size()) - 1);
    }

    const std::vector<std::string> models =
        tts ? options.tts_models : mt_model_ids(value.provider_index);

    if (!models.empty()) {
        value.model_index = std::clamp(value.model_index, 0,
                                       static_cast<int>(models.size()) - 1);
    }

    form_draw drawn;

    const row_boxes provider_row = split_row(content, top);
    const float model_top = top + row_gap + engine::ui::row_height;
    const row_boxes model_row = split_row(content, model_top);
    const float key_top = top + (row_gap + engine::ui::row_height) * 2.0f;
    const row_boxes key_row = split_row(content, key_top);

    drawn.provider_box = provider_row.control;

    const rect model_control = model_box(content, top, model_trailing);

    drawn.model_box = model_control;

    // The dropdown panels of either row open last, over the other rows, so
    // every control of this form must ignore the click that picks an option.
    panel_block covered(frame);

    covered.cover(value.provider_open, provider_row.control, providers.size());
    covered.cover(value.model_open, model_control, models.size());

    field_label(frame,

                {provider_row.label.x, top, provider_row.label.w,
                 engine::ui::row_height},

                i18n::tr(tts ? i18n::key::roomOnlineTtsProvider
                             : i18n::key::roomOnlineMtProvider),
                opacity);

    if (!providers.empty() &&
        engine::ui::dropdown_button(
            frame, provider_id(which), provider_row.control,
            providers[static_cast<std::size_t>(value.provider_index)],
            value.provider_open, true, opacity)) {
        value.model_open = false;
        drawn.result.provider_pressed = true;
    }

    field_label(frame,

                {model_row.label.x, model_top, model_row.label.w,
                 engine::ui::row_height},

                i18n::tr(tts ? i18n::key::roomOnlineTtsModel
                             : i18n::key::roomOnlineMtModel),
                opacity);

    if (!models.empty() &&
        engine::ui::dropdown_button(
            frame, model_id(which), model_control,
            models[static_cast<std::size_t>(value.model_index)],
            value.model_open, true, opacity)) {
        value.provider_open = false;
        drawn.result.model_pressed = true;
    }

    field_label(
        frame,
        {key_row.label.x, key_top, key_row.label.w, engine::ui::row_height},

        i18n::tr(tts ? i18n::key::roomOnlineTtsKey
                     : i18n::key::roomOnlineMtKey),
        opacity);

    const engine::ui::text_input_result typed = password_field(
        frame, key_id(which), key_row.control, value.key, 0, opacity);

    drawn.result.key_changed = typed.changed;
    drawn.bottom = key_top + engine::ui::row_height;

    return drawn;
}

form_result draw_panels(frame_state &frame, const labels &options, stage which,
                        form value, const rect &content, float top,
                        float model_trailing, float opacity) {
    const bool tts = which == stage::Tts;

    const std::vector<std::string> &providers =
        tts ? options.tts_providers : options.mt_providers;

    const std::vector<std::string> models =
        tts ? options.tts_models : mt_model_ids(value.provider_index);

    const row_boxes provider_row = split_row(content, top);
    const rect model_control = model_box(content, top, model_trailing);

    form_result result;

    result.provider_picked =
        dropdown_animated(frame, provider_id(which), provider_row.control,
                          providers, value.provider_index, value.provider_open,
                          opacity) >= 0;

    result.model_picked =
        dropdown_animated(frame, model_id(which), model_control, models,
                          value.model_index, value.model_open, opacity) >= 0;

    return result;
}

bool busy(const voices &value) { return !value.jobs.empty(); }

bool fetching(const voices &value) {
    return value.ids.empty() && !value.jobs.empty() &&
           !value.jobs.front()->delete_operation;
}

float list_height(std::size_t count) {
    return count == 0 ? voice_empty_height
                      : static_cast<float>(count) * voice_row_pitch;
}

void reload(core::state &game, voices value, const std::string &key) {
    const std::string resolved = engine::online::resolve_api_key(
        std::string(engine::online::dashscope_provider_id), key);

    if (resolved != value.api_key) {
        value.ids.clear();
    }

    value.api_key = resolved;

    if (value.api_key.empty()) {
        return;
    }

    queue_list(game, value);
}

void remove(core::state &game, voices value, std::size_t index) {
    if (!value.jobs.empty() || index >= value.ids.size()) {
        return;
    }

    submit_voice_job(game, value, value.api_key, value.ids[index], true, false,
                     i18n::key::roomClonedVoiceDeleteFailed);
}

void remove_all(core::state &game, voices value) {
    if (!value.jobs.empty() || value.ids.empty()) {
        return;
    }

    submit_voice_job(game, value, value.api_key, "", true, true,
                     i18n::key::roomClonedVoiceDeleteFailed);
}

void cancel(voices value) {
    for (std::unique_ptr<online_voice_job> &job : value.jobs) {
        job->wanted = false;
    }
}

std::vector<voice_completion> take_completions(std::string_view screen) {
    std::vector<voice_completion> taken;

    const std::lock_guard<std::mutex> lock(completions_mutex());

    std::vector<voice_completion> &queue = completions();

    for (std::size_t index = 0; index < queue.size();) {
        if (queue[index].screen == screen) {
            taken.push_back(std::move(queue[index]));

            queue.erase(queue.begin() + static_cast<std::ptrdiff_t>(index));
        } else {
            ++index;
        }
    }

    return taken;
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

        if (value.jobs.empty()) {
            break;
        }

        const bool wanted = value.jobs.front()->wanted;

        value.jobs.erase(value.jobs.begin());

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
            value.ids = completion.voice_ids;
        } else {
            show_voice_error(game, i18n::key::roomClonedVoiceListFailed);
        }
    }
}

void draw_voice_list(frame_state &frame, core::state &game, voices value,
                     std::string_view scroll_name, std::string_view delete_name,
                     const rect &box, float opacity) {
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);
    const float rows_height = list_height(value.ids.size());

    const engine::ui::widget_id scroll_id = widget_key(scroll_name);

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, box, rows_height);

    if (value.ids.empty()) {
        field_label(frame, {box.x, box.y, box.w, voice_empty_height},

                    i18n::tr(fetching(value)
                                 ? i18n::key::roomClonedVoicesFetching
                                 : i18n::key::roomClonedVoicesEmpty),
                    alpha);

        engine::ui::scroll_area_end(frame, scroll_id, box, rows_height, offset,
                                    alpha);

        return;
    }

    const std::string_view delete_text = i18n::tr(i18n::key::commonDelete);

    const engine::ui::text_style delete_style =
        engine::ui::make_text_style(theme::small_size, theme::body_text,
                                    text_align::Center, engine::ui::row_height);

    const float delete_width = frame.text->measure(delete_text, delete_style) +
                               (voice_delete_padding + theme::stroke) * 2.0f;

    const engine::ui::text_style voice_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(alpha),
        text_align::Left, voice_row_height);

    engine::ui::button_style style;
    style.disabled = busy(value);
    style.font_size = theme::small_size;
    style.alpha = alpha;

    std::size_t removed = SIZE_MAX;

    for (std::size_t index = 0; index < value.ids.size(); ++index) {
        const rect row{
            box.x, box.y - offset + voice_row_pitch * static_cast<float>(index),
            box.w, voice_row_height};

        if (frame.hot(row)) {
            frame.draw->fill(row, theme::control_hover.scaled_alpha(alpha));
        }

        frame.text->draw(*frame.draw, value.ids[index],
                         {row.x, row.y, row.w, voice_row_height}, voice_style);

        const rect delete_box{row.right() - delete_width,
                              row.y + (voice_row_height - 26.0f) * 0.5f,
                              delete_width, 26.0f};

        if (engine::ui::button(frame, widget_key(delete_name, index),
                               delete_box, delete_text, style)) {
            removed = index;
        }
    }

    engine::ui::scroll_area_end(frame, scroll_id, box, rows_height, offset,
                                alpha);

    if (removed != SIZE_MAX) {
        remove(game, value, removed);
    }
}

} // namespace mano::game::ui::online_config_fields
