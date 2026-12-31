#ifndef MANO_GAME_UI_ONLINE_API_DIALOG_TYPES_H
#define MANO_GAME_UI_ONLINE_API_DIALOG_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/core/text_list_types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form_types.h"

/// Which online configuration modal is shown.
typedef enum mano_online_config_dialog {
    MANO_ONLINE_CONFIG_DIALOG_TTS = 0,
    MANO_ONLINE_CONFIG_DIALOG_MT,
    MANO_ONLINE_CONFIG_DIALOG_BOTS
} mano_online_config_dialog_t;

/// One queued online voice deletion job; `api_key` and `voice_id` are
/// `malloc`ed and owned by the job.
typedef struct mano_online_voice_job {
    char *api_key;
    char *voice_id;
    bool delete_operation;
    bool delete_all_operation;
    bool wanted;
} mano_online_voice_job_t;

typedef struct mano_online_voice_job_list {
    mano_online_voice_job_t *items;
    size_t count;
    size_t capacity;
} mano_online_voice_job_list_t;

/// One online provider configuration dialog.
typedef struct mano_online_config_modal {
    bool open;
    bool closing;
    mano_fade_t fade;
    mano_dropdown_state_t provider;
    mano_dropdown_state_t model;
    char *key;
    bool focus_request;
} mano_online_config_modal_t;

/// The cloned voice list and its confirmation dialog.
typedef struct mano_online_voices_modal {
    bool open;
    bool closing;
    mano_fade_t fade;
    bool confirm_open;
    mano_fade_t confirm_fade;
    char *api_key;
    mano_text_list_t ids;
    mano_online_voice_job_list_t jobs;
    uint64_t session;
} mano_online_voices_modal_t;

/// Per-screen state of the shared online API dialogs.
typedef struct mano_online_api_state {
    mano_online_config_modal_t tts;
    mano_online_config_modal_t mt;
    mano_online_config_modal_t bots;
    mano_online_voices_modal_t voices;
    char *label_language;
    mano_text_list_t tts_provider_labels;
    mano_text_list_t mt_provider_labels;
    mano_text_list_t bots_provider_labels;
} mano_online_api_state_t;

#endif // MANO_GAME_UI_ONLINE_API_DIALOG_TYPES_H
