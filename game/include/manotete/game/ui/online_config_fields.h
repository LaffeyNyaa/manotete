#ifndef MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_H
#define MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/online/tokenhub_client.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/online_api_dialog.h"

namespace manotete::game::ui::online_config_fields {
/** Width of the online config panel, shared so both screens' modals present the
    same measure. */
inline constexpr float panel_width = 760.0F;

/** Width of the cloned voice modal both screens open. */
inline constexpr float voice_panel_width = 560.0F;

/** Height of the three rows of one online form, without the gap above it. */
inline constexpr float form_height =
    (3.0F * (engine::ui::row_height + row_gap)) - row_gap;

/** Horizontal room the action buttons of the online rows reserve for their
    text, so a button never clips its label. */
inline constexpr float voices_button_padding = 16.0F;

inline constexpr float voice_delete_padding = 24.0F;
inline constexpr float voice_cancel_padding = 32.0F;

/** Gap between the model box of the speech form and the cloned voice button
    beside it. */
inline constexpr float voices_button_gap = 8.0F;

/** Gap between the last form row and the footer of an online modal. */
inline constexpr float footer_gap = 16.0F;

/** Gap above the cloned voice list. */
inline constexpr float voice_list_gap = 8.0F;

/** Height of one cloned voice row, the distance between two of them and the
    box the empty hint takes. */
inline constexpr float voice_row_height = 32.0F;

inline constexpr float voice_row_pitch = 40.0F;
inline constexpr float voice_empty_height = 30.0F;

/** Height over which the cloned voice modal scrolls its rows instead of growing
    past the screen. */
inline constexpr float voice_list_max = 320.0F;

/** Provider ids of the speech stage in the order of their dropdown. */
inline constexpr std::array tts_provider_ids = {
    engine::online::dashscope_provider_id,
    engine::online::fishaudio_provider_id,
};

/** Provider ids of the translation stage in the order of their dropdown. */
inline constexpr std::array mt_provider_ids = {
    engine::online::dashscope_provider_id,
    engine::online::tokenhub_provider_id,
};

/** Provider id of the DeepSeek chat service, which serves no speech or
    translation stage. */
inline constexpr std::string_view deepseek_provider_id = "deepseek";

/** Provider ids of the computer players' chat stage in the order of their
    dropdown. */
inline constexpr std::array bots_provider_ids = {
    engine::online::dashscope_provider_id,
    engine::online::tokenhub_provider_id,
    deepseek_provider_id,
};

/** Chat model ids of the DashScope provider in dropdown order. */
inline constexpr std::array bots_dashscope_model_ids =
    std::to_array<std::string_view>(
        {"qwen3.8-flash", "qwen3.8-max", "qwen4-max", "deepseek-v4.1-flash"});

/** Chat model ids of the TokenHub provider in dropdown order. */
inline constexpr std::array bots_tokenhub_model_ids =
    std::to_array<std::string_view>(
        {"hy4-flash", "hy4", "deepseek-v4.1-flash-1017"});

/** Chat model ids of the DeepSeek provider in dropdown order. */
inline constexpr std::array bots_deepseek_model_ids =
    std::to_array<std::string_view>({"deepseek-flash"});

/** The online stages, speech synthesis, machine translation and the computer
    players' chat, whose settings the shared form edits. */
enum class stage : std::uint8_t { Tts, Mt, Bots };

/** The localized dropdown labels of the three stages. */
struct labels {
    std::string *language = nullptr;
    std::vector<std::string> *tts_providers = nullptr;
    std::vector<std::string> *mt_providers = nullptr;
    std::vector<std::string> *bots_providers = nullptr;
};

/** Rebuilds the dropdown labels when the interface language changed, since
    they mix localized text and fixed model ids. */
void sync_labels(labels value);

/** The speech models of one provider; model indices never cross providers. */
std::vector<std::string> tts_model_ids(int provider_index);

/** The translation model ids of the provider at `provider_index`, in dropdown
    order. */
std::vector<std::string> mt_model_ids(int provider_index);

/** The chat model ids of the provider at `provider_index`, in dropdown
    order. */
std::vector<std::string> bots_model_ids(int provider_index);

/** The provider labels of one stage, in dropdown order. */
const std::vector<std::string> &providers_of(const labels &options,
                                             stage which);

/** The speech, translation or chat model ids of `which` and the provider at
    `provider_index`, in dropdown order. */
std::vector<std::string> model_ids(stage which, int provider_index);

/** The dropdown position of `provider_id` for `which`; unknown ids take the
    first position. */
int provider_index_of(stage which, std::string_view provider_id);

/** The dropdown position of `model_id` for the chosen provider; unknown ids
    take the first position. */
int model_index_of(stage which, int provider_index, std::string_view model_id);

/** The provider id at a dropdown position of `which`. */
std::string_view provider_id_at(stage which, int provider_index);

/** The model id at a model dropdown position of `which` and its provider. */
/** Indexes of the chosen provider and model, bundled so a call cannot trade
    the two dropdown positions by mistake. */
struct model_choice {
    int provider = 0;
    int model = 0;
};

std::string model_id_at(stage which, model_choice choice);

/** The option and key state one form edits; every member points at the
    state of the screen drawing it, so neither screen keeps a second copy. */
struct form {
    bool *provider_open = nullptr;
    int *provider_index = nullptr;
    bool *model_open = nullptr;
    int *model_index = nullptr;
    std::string *key = nullptr;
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

/** Width the model row keeps free for a screen specific button; its own type so
    a call cannot trade it for the row's top coordinate or fade. */
struct trailing_space {
    float value = 0.0F;
};

/** A model row that reserves no room for a screen specific button. */
inline constexpr trailing_space no_trailing_space{};

/** Where the form stopped, the two value boxes its panels open from and what it
    changed; the boxes let the caller block input under an open panel. */
struct form_draw {
    float bottom = 0.0F;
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
                    float top,
                    trailing_space model_trailing = no_trailing_space,
                    float opacity = 1.0F);

/** Draws the dropdown option panels of one form and returns the picked
    options; call it after the footer press was handled. */
form_result draw_panels(engine::ui::frame_state &frame, const labels &options,
                        stage which, form value,
                        const engine::ui::rect &content, float top,
                        trailing_space model_trailing = no_trailing_space,
                        float opacity = 1.0F);

/** The cloned voice list of the account and the operations still in flight;
    `screen` tags the operations of one screen and `session` of one opening of
    that screen, so a result never applies to another screen's list or to a
    later opening. */
struct voices {
    std::vector<std::string> *ids = nullptr;
    std::vector<std::unique_ptr<online_voice_job>> *jobs = nullptr;
    std::string *api_key = nullptr;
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

/** The widget name pair of one cloned voice list; bundled because swapping two
    adjacent names silently gives two lists one scroll id. */
struct voice_list_names {
    std::string_view scroll;
    std::string_view remove;
};

/** Draws the cloned voice rows scrolled inside `box`; both widget names must be
    unique per screen because the two screens share the same widget registry. */
void draw_voice_list(engine::ui::frame_state &frame, core::state &game,
                     voices value, voice_list_names names,
                     const engine::ui::rect &box, float opacity = 1.0F);
} // namespace manotete::game::ui::online_config_fields

#endif // MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_H
