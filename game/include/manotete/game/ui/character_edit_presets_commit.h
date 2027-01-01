#ifndef MANO_GAME_UI_CHARACTER_EDIT_PRESETS_COMMIT_H
#define MANO_GAME_UI_CHARACTER_EDIT_PRESETS_COMMIT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/text_list_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_character mano_character_t;

/// Validates every draft preset and reports the first problem in the modal's
/// message line.
bool mano_character_edit_presets_valid(const mano_game_t *game,
                                       const mano_character_t *entry);

/// Removes one stored voice file, keeping its absence silent.
void mano_character_edit_remove_voice_file(const mano_game_t *game,
                                           const char *relative,
                                           size_t relative_size);

/// Deletes candidate voice paths no preset references any more.
void mano_character_edit_remove_unreferenced_voices(
    const mano_game_t *game, const mano_character_t *entry,
    const mano_text_list_t *candidates);

/// Opens the modal on a snapshot of the stored presets.
void mano_character_edit_open_presets_modal(const mano_game_t *game,
                                            const mano_frame_t *frame);

/// Copies `entry->presets` into the editor's flat (name, text, voice) snapshot.
void mano_character_edit_presets_snapshot_store(const mano_game_t *game,
                                                const mano_character_t *entry);

/// Replaces `entry->presets` from the editor's flat snapshot.
void mano_character_edit_presets_snapshot_restore(const mano_game_t *game,
                                                  mano_character_t *entry);

/// @return Number of presets held in the editor's flat snapshot.
size_t mano_character_edit_presets_snapshot_count(const mano_game_t *game);

#endif // MANO_GAME_UI_CHARACTER_EDIT_PRESETS_COMMIT_H
