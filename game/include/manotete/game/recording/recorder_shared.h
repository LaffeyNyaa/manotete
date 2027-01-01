#ifndef MANO_GAME_RECORDING_RECORDER_SHARED_H
#define MANO_GAME_RECORDING_RECORDER_SHARED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session_context.h"
#include "manotete/game/recording/capture_journal.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/recording/recorder_assets_types.h"

/// Shared helpers for the recorder implementation files.

typedef struct mano_recorder_string_set {
    char **items;
    size_t count;
    size_t capacity;
} mano_recorder_string_set_t;

typedef struct mano_recorder_capture mano_recorder_capture_t;

char *mano_recorder_copy_text(const char *text, size_t size);

bool mano_recorder_string_set_add(mano_recorder_string_set_t *set,
                                  const char *text, size_t size);

void mano_recorder_string_set_destroy(mano_recorder_string_set_t *set);

void mano_recorder_report_failure(void *context, const char *reason,
                                  size_t reason_size);

uint64_t mano_recorder_ticks(const mano_recorder_t *recorder);

uint64_t mano_recorder_start_ticks(const mano_recorder_t *recorder);

mano_capture_journal_t *mano_recorder_journal(mano_recorder_t *recorder);

mano_session_t *mano_recorder_session(mano_recorder_t *recorder);

bool mano_recorder_finishing(mano_recorder_t *recorder);

void mano_recorder_queue_assets(mano_recorder_t *recorder,
                                const mano_asset_copy_list_t *copies);

void mano_recorder_record_character(mano_recorder_t *recorder,
                                    const mano_session_context_t *context,
                                    const mano_play_player_t *member);

mano_recorder_capture_t *mano_recorder_capture_create(void);

void mano_recorder_capture_destroy(mano_recorder_capture_t *capture);

mano_recorder_capture_t *mano_recorder_capture_state(mano_recorder_t *recorder);

bool mano_recorder_capture_mark_character(mano_recorder_capture_t *capture,
                                          const char *id, size_t id_size);

void mano_recorder_capture_seed_music(mano_recorder_capture_t *capture,
                                      uint32_t index);

void mano_recorder_capture_retry_item_images(mano_recorder_t *recorder);

#endif // MANO_GAME_RECORDING_RECORDER_SHARED_H
