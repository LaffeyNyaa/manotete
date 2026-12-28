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
#include "manotete/game/core/game.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/online_config_fields_types.h"

namespace manotete::game::ui::online_config_fields {
/// Width of the online config panel, shared so both screens' modals present the
/// same measure.
inline constexpr float panel_width = 760.0F;

/// Width of the cloned voice modal both screens open.
inline constexpr float voice_panel_width = 560.0F;

/// Height of the three rows of one online form, without the gap above it.
inline constexpr float form_height =
    (3.0F * (engine::ui::row_height + row_gap)) - row_gap;

/// Horizontal room the action buttons of the online rows reserve for their
/// text, so a button never clips its label.
inline constexpr float voices_button_padding = 16.0F;

inline constexpr float voice_delete_padding = 24.0F;
inline constexpr float voice_cancel_padding = 32.0F;

/// Gap between the model box of the speech form and the cloned voice button
/// beside it.
inline constexpr float voices_button_gap = 8.0F;

inline constexpr float footer_gap = 16.0F;

inline constexpr float voice_list_gap = 8.0F;

/// Height of one cloned voice row, the distance between two of them and the
/// box the empty hint takes.
inline constexpr float voice_row_height = 32.0F;

inline constexpr float voice_row_pitch = 40.0F;
inline constexpr float voice_empty_height = 30.0F;

/// Height over which the cloned voice modal scrolls its rows instead of growing
/// past the screen.
inline constexpr float voice_list_max = 320.0F;

/// Provider ids of the speech stage in the order of their dropdown.
inline constexpr std::array tts_provider_ids = {
    engine::online::dashscope_provider_id,
    engine::online::fishaudio_provider_id,
};

/// Provider ids of the translation stage in the order of their dropdown.
inline constexpr std::array mt_provider_ids = {
    engine::online::dashscope_provider_id,
    engine::online::tokenhub_provider_id,
};

/// Provider id of the DeepSeek chat service, which serves no speech or
/// translation stage.
inline constexpr std::string_view deepseek_provider_id = "deepseek";

/// Provider ids of the computer players' chat stage in the order of their
/// dropdown.
inline constexpr std::array bots_provider_ids = {
    engine::online::dashscope_provider_id,
    engine::online::tokenhub_provider_id,
    deepseek_provider_id,
};

/// Chat model ids of the DashScope provider in dropdown order.
inline constexpr std::array bots_dashscope_model_ids =
    std::to_array<std::string_view>(
        {"qwen3.8-flash", "qwen3.8-max", "qwen4-max", "deepseek-v4.1-flash"});

/// Chat model ids of the TokenHub provider in dropdown order.
inline constexpr std::array bots_tokenhub_model_ids =
    std::to_array<std::string_view>({"hy4-flash", "deepseek/deepseek-flash"});

/// Chat model ids of the DeepSeek provider in dropdown order.
inline constexpr std::array bots_deepseek_model_ids =
    std::to_array<std::string_view>({"deepseek-flash"});

/// Rebuilds the dropdown labels when the interface language changed, since
/// they mix localized text and fixed model ids.
void sync_labels(labels value);

/// The speech models of one provider; model indices never cross providers.
std::vector<std::string> tts_model_ids(int provider_index);

/// The translation model ids of the provider at `provider_index`, in dropdown
/// order.
std::vector<std::string> mt_model_ids(int provider_index);

/// The chat model ids of the provider at `provider_index`, in dropdown
/// order.
std::vector<std::string> bots_model_ids(int provider_index);

/// The provider labels of one stage, in dropdown order.
const std::vector<std::string> &providers_of(const labels &options,
                                             stage which);

/// The speech, translation or chat model ids of `which` and the provider at
/// `provider_index`, in dropdown order.
std::vector<std::string> model_ids(stage which, int provider_index);

/// The dropdown position of `provider_id` for `which`; unknown ids take the
/// first position.
/// @throws std::out_of_range on a malformed dropdown; std::bad_alloc on
/// allocation.
int provider_index_of(stage which, std::string_view provider_id);

/// The dropdown position of `model_id` for the chosen provider; unknown ids
/// take the first position.
/// @throws std::out_of_range on a malformed dropdown; std::bad_alloc on
/// allocation.
int model_index_of(stage which, int provider_index, std::string_view model_id);

/// The provider id at a dropdown position of `which`.
std::string_view provider_id_at(stage which, int provider_index);

/// The model id at a model dropdown position of `which` and its provider.
std::string model_id_at(stage which, model_choice choice);

/// A model row that reserves no room for a screen specific button.
inline constexpr trailing_space no_trailing_space{};

/// The key field widget id, so a screen can focus it after opening.
engine::ui::widget_id key_id(stage which);

bool busy(const voices &value);

/// Whether a list fetch is still running for a list that has nothing to show,
/// so the empty hint can say the voices are being fetched instead of missing.
bool fetching(const voices &value);

/// Height the cloned voice rows take for `count` voices; zero shows the empty
/// hint instead.
float list_height(std::size_t count);

/// Marks the queued operations unwanted, so a list closed before they finish
/// never applies their result to a later opening.
void cancel(voices value);

struct online_config_fields_helpers {
    /// Draws the provider, model and key rows of one stage from `top` inside
    /// `content`; `model_trailing` reserves room on the right of the model row
    /// for a screen specific button. The dropdown panels are drawn separately
    /// by `draw_panels`, so a screen that closes on its footer press never
    /// leaves a panel behind.
    static form_draw
    draw_form(engine::ui::frame &frame, const labels &options, stage which,
              form value, const engine::ui::rect &content, float top,
              trailing_space model_trailing = no_trailing_space,
              float opacity = 1.0F);

    /// Draws the dropdown option panels of one form and returns the picked
    /// options; call it after the footer press was handled.
    static form_result
    draw_panels(engine::ui::frame &frame, const labels &options, stage which,
                form value, const engine::ui::rect &content, float top,
                trailing_space model_trailing = no_trailing_space,
                float opacity = 1.0F);

    /// Draws the cloned voice rows scrolled inside `box`; both widget names
    /// must be unique per screen because the two screens share the same widget
    /// registry.
    static void draw_voice_list(engine::ui::frame &frame, core::game &game,
                                voices value, voice_list_names names,
                                const engine::ui::rect &box,
                                float opacity = 1.0F);

    /// Draws the visible voice rows of one list under `layout`; `names`
    /// identifies the widget ids unique to the screen drawing it.
    static void draw_voice_rows(engine::ui::frame &frame, core::game &game,
                                voices value, voice_list_names names,
                                const engine::ui::rect &box,
                                const voice_row_layout &layout);
};
} // namespace manotete::game::ui::online_config_fields

#endif // MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_H
