#ifndef MANOTETE_GAME_UI_ONLINE_API_DIALOG_TYPES_H
#define MANOTETE_GAME_UI_ONLINE_API_DIALOG_TYPES_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace manotete::game::ui {
struct online_voice_job {
    std::string api_key;
    std::string voice_id;
    bool delete_operation = false;
    bool delete_all_operation = false;
    bool wanted = false;
};

enum class online_config_dialog : std::uint8_t { Tts, Mt, Bots };

struct online_config_modal {
    bool open = false;
    bool closing = false;
    float fade = 0.0F;
    bool provider_open = false;
    int provider_index = 0;
    bool model_open = false;
    int model_index = 0;
    std::string key;
    bool focus_request = false;
};

struct online_voices_modal {
    bool open = false;
    bool closing = false;
    float fade = 0.0F;
    bool confirm_open = false;
    float confirm_fade = 0.0F;
    std::string api_key;
    std::vector<std::string> ids;
    std::vector<std::unique_ptr<online_voice_job>> jobs;
    std::uint64_t session = 0;
};

/// Per-screen state of the shared online API dialogs. Both the new-game screen
/// and the script editor own one copy, so one implementation draws both.
struct online_api_state {
    online_config_modal tts;
    online_config_modal mt;

    /// The computer players' chat model window; the new-game screen owns it,
    /// so the script editor never opens it.
    online_config_modal bots;

    online_voices_modal voices;
    std::string label_language;
    std::vector<std::string> tts_provider_labels;
    std::vector<std::string> mt_provider_labels;
    std::vector<std::string> bots_provider_labels;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ONLINE_API_DIALOG_TYPES_H
