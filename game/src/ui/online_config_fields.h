#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/online/dashscope.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/online_api_dialog.h"

namespace mano::game::ui::online_config_fields {

/** Width of the online config panel, shared so both screens' modals present the
    same measure. */
inline constexpr float panel_width = 760.0f;

/** Width of the cloned voice modal both screens open. */
inline constexpr float voice_panel_width = 560.0f;

/** Height of the three rows of one online form, without the gap above it. */
inline constexpr float form_height =
    3.0f * (engine::ui::row_height + row_gap) - row_gap;

/** Horizontal room the action buttons of the online rows reserve for their
    text, so a button never clips its label. */
inline constexpr float voices_button_padding = 16.0f;

inline constexpr float voice_delete_padding = 24.0f;
inline constexpr float voice_cancel_padding = 32.0f;

/** Gap between two buttons drawn side by side in one row. */
inline constexpr float buttons_gap = 8.0f;

/** Footer metrics of the online modals. */
inline constexpr float footer_gap = 16.0f;

inline constexpr float footer_height = 40.0f;

/** Height of one cloned voice row, the distance between two of them and the
    box the empty hint takes. */
inline constexpr float voice_row_height = 32.0f;

inline constexpr float voice_row_pitch = 40.0f;
inline constexpr float voice_empty_height = 30.0f;

/** Height over which the cloned voice modal scrolls its rows instead of growing
    past the screen. */
inline constexpr float voice_list_max = 320.0f;

inline constexpr int label_size = 16;
inline constexpr int small_button_size = 16;

/** Model ids of the online speech models in the order of their dropdown; both
    screens map a chosen index through it. */
inline constexpr std::string_view tts_model_ids[] = {
    engine::online::dashscope_tts_model_id,
    engine::online::dashscope_tts_alt_model_id,
};

/** Builds a text style with the metrics the online rows use. */
inline engine::ui::text_style make_text_style(int size,
                                              const engine::ui::color &tint,
                                              engine::ui::text_align align,
                                              float line_height) {
    engine::ui::text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;
    style.line_height = line_height;

    return style;
}

/** The two online stages, speech synthesis and machine translation, whose
    settings the shared form edits. */
enum class stage { Tts, Mt };

/** The localized dropdown labels of both stages. */
struct labels {
    std::string &language;
    std::vector<std::string> &providers;
    std::vector<std::string> &tts_models;
    std::vector<std::string> &mt_models;
};

/** Rebuilds the dropdown labels when the interface language changed, since
    they mix localized text and fixed model ids. */
void sync_labels(labels value);

/** The option and key state one form edits; every member binds to the state of
    the screen drawing it, so neither screen keeps a second copy. */
struct form {
    bool &provider_open;
    int &provider_index;
    bool &model_open;
    int &model_index;
    std::string &key;
};

/** What the form changed in one frame, so each screen applies its own
    persistence and focus rules. */
struct form_result {
    bool provider_pressed = false;
    bool model_pressed = false;
    bool provider_picked = false;
    bool model_picked = false;
    bool key_changed = false;
};

/** Where the form stopped, the two value boxes its panels open from and what it
    changed; the boxes let the caller block input under an open panel. */
struct form_draw {
    float bottom = 0.0f;
    engine::ui::rect provider_box;
    engine::ui::rect model_box;
    form_result result;
};

/** The key field widget id, so a screen can focus it after opening. */
engine::ui::widget_id key_id(stage which);

/** Draws the provider, model and key rows of one stage from `top` inside
    `content`; `model_trailing` reserves room on the right of the model row for
    a screen specific button. The dropdown panels are drawn separately by
    `draw_panels`, so a screen that closes on its footer press never leaves a
    panel behind. */
form_draw draw_form(engine::ui::frame_state &frame, const labels &options,
                    stage which, form value, const engine::ui::rect &content,
                    float top, float model_trailing = 0.0f,
                    float opacity = 1.0f);

/** Draws the dropdown option panels of one form and returns the picked
    options; call it after the footer press was handled. */
form_result draw_panels(engine::ui::frame_state &frame, const labels &options,
                        stage which, form value,
                        const engine::ui::rect &content, float top,
                        float model_trailing = 0.0f, float opacity = 1.0f);

/** The cloned voice list of the account and the operations still in flight;
    `screen` tags the operations of one screen and `session` of one opening of
    that screen, so a result never applies to another screen's list or to a
    later opening. */
struct voices {
    std::vector<std::string> &ids;
    std::vector<std::unique_ptr<online_voice_job>> &jobs;
    std::string &api_key;
    std::string_view screen;
    std::uint64_t session = 0;
};

/** Whether a list fetch or a deletion is still running. */
bool busy(const voices &value);

/** Whether a list fetch is still running for a list that has nothing to show,
    so the empty hint can say the voices are being fetched instead of missing.
 */
bool fetching(const voices &value);

/** Height the cloned voice rows take for `count` voices; zero shows the empty
    hint instead. */
float list_height(std::size_t count);

/** Resolves `key` through the provider environment fallback and queues the
    account's cloned voice list; an unresolvable key clears the list instead of
    sending a request that cannot succeed. */
void reload(core::state &game, voices value, const std::string &key);

/** Queues the deletion of the voice at `index`; ignored while another
    operation runs. */
void remove(core::state &game, voices value, std::size_t index);

/** Queues deleting every cloned voice of the account; ignored while another
    operation runs or the list is empty. */
void remove_all(core::state &game, voices value);

/** Marks the queued operations unwanted, so a list closed before they finish
    never applies their result to a later opening. */
void cancel(voices value);

/** Collects the finished operations and applies their result while `active`;
    call it every frame while the screen exists, even with the list closed, so
    its finished operations keep meeting their opening. */
void poll(core::state &game, voices value, bool active);

/** Draws the cloned voice rows scrolled inside `box`; both widget names must be
    unique per screen because the two screens share the same widget registry. */
void draw_voice_list(engine::ui::frame_state &frame, core::state &game,
                     voices value, std::string_view scroll_name,
                     std::string_view delete_name, const engine::ui::rect &box,
                     float opacity = 1.0f);

} // namespace mano::game::ui::online_config_fields
