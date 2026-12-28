#ifndef MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_TYPES_H
#define MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_TYPES_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/online_api_dialog_types.h"

namespace manotete::game::ui::online_config_fields {
/// The online stages, speech synthesis, machine translation and the computer
/// players' chat, whose settings the shared form edits.
enum class stage : std::uint8_t { Tts, Mt, Bots };

/// The localized dropdown labels of the three stages.
struct labels {
    std::string *language = nullptr;
    std::vector<std::string> *tts_providers = nullptr;
    std::vector<std::string> *mt_providers = nullptr;
    std::vector<std::string> *bots_providers = nullptr;
};

/// The model id at a model dropdown position of `which` and its provider.
/// Indexes of the chosen provider and model, bundled so a call cannot trade
/// the two dropdown positions by mistake.
struct model_choice {
    int provider = 0;
    int model = 0;
};

/// The option and key state one form edits; every member points at the
/// state of the screen drawing it, so neither screen keeps a second copy.
struct form {
    bool *provider_open = nullptr;
    int *provider_index = nullptr;
    bool *model_open = nullptr;
    int *model_index = nullptr;
    std::string *key = nullptr;
};

/// What the form changed in one frame, so each screen applies its own
/// persistence and focus rules.
struct form_result {
    bool provider_pressed = false;
    bool model_pressed = false;
    bool provider_picked = false;
    bool model_picked = false;
    bool key_changed = false;
};

/// Width the model row keeps free for a screen specific button; its own type so
/// a call cannot trade it for the row's top coordinate or fade.
struct trailing_space {
    float value = 0.0F;
};

/// Where the form stopped, the two value boxes its panels open from and what it
/// changed; the boxes let the caller block input under an open panel.
struct form_draw {
    float bottom = 0.0F;
    engine::ui::rect provider_box;
    engine::ui::rect model_box;
    form_result result;
};

/// The cloned voice list of the account and the operations still in flight;
/// `screen` tags the operations of one screen and `session` of one opening of
/// that screen, so a result never applies to another screen's list or to a
/// later opening.
struct voices {
    std::vector<std::string> *ids = nullptr;
    std::vector<std::unique_ptr<online_voice_job>> *jobs = nullptr;
    std::string *api_key = nullptr;
    std::string_view screen;
    std::uint64_t session = 0;
};

/// The widget name pair of one cloned voice list; bundled because swapping two
/// adjacent names silently gives two lists one scroll id.
struct voice_list_names {
    std::string_view scroll;
    std::string_view remove;
};

/// The scroll offset and fade opacity one voice row paints under.
struct voice_row_layout {
    float offset = 0.0F;
    float alpha = 1.0F;
};
} // namespace manotete::game::ui::online_config_fields

#endif // MANOTETE_GAME_UI_ONLINE_CONFIG_FIELDS_TYPES_H
