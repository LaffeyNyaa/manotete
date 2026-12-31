#ifndef MANO_GAME_RECORDING_PLAYBACK_H
#define MANO_GAME_RECORDING_PLAYBACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_types.h"

typedef enum mano_playback_status {
    MANO_PLAYBACK_LOADING = 0,
    MANO_PLAYBACK_READY,
    MANO_PLAYBACK_FAILED,
} mano_playback_status_t;

/// Plays one recording into the shared play screen as an observer. Loading,
/// seeking and voice decoding all run on background threads; the room shown to
/// the interface only swaps when the new state is ready.
typedef struct mano_playback mano_playback_t;

/// Starts loading the recording; `update` collects the result.
/// `game` supplies audio, assets, music ownership and screen transition state.
mano_playback_t *mano_playback_create(mano_game_t *game, const char *directory,
                                      size_t directory_size);

/// Stops music, releases the activity lock and joins the workers; NULL no-op.
void mano_playback_destroy(mano_playback_t *playback);

/// Collects worker results, advances the playhead and syncs music and voices.
void mano_playback_update(mano_playback_t *playback);

/// Gates `MANO_PLAYBACK_READY` behind every texture the replay draws, the
/// music track that starts first and the voices of the first preload window,
/// then fades the picture in from black and starts the clock and the audio
/// once the fade ends. Off by default; the menu backdrop keeps it off.
void mano_playback_set_reveal(mano_playback_t *playback, bool enabled);

/// @return The black reveal cover, 1 down to 0 over the fade; 0 when the
/// playback does not use the reveal gate or has already started.
float mano_playback_reveal(const mano_playback_t *playback);

/// @return The observer driver backed by this playback, borrowed for its
/// lifetime; NULL when `playback` is NULL.
mano_play_driver_t *mano_playback_driver(mano_playback_t *playback);

mano_playback_status_t mano_playback_state(const mano_playback_t *playback);

/// @return Borrowed localized failure text, or empty string.
const char *mano_playback_error(const mano_playback_t *playback);

/// @return Borrowed recording directory.
const char *mano_playback_directory(const mano_playback_t *playback);

/// True while loading, seeking or decoding work is still in flight.
bool mano_playback_busy(const mano_playback_t *playback);

/// @return Borrowed room state at the current playhead and camera scene.
mano_play_room_t *mano_playback_room(mano_playback_t *playback);

double mano_playback_position(const mano_playback_t *playback);
double mano_playback_duration(const mano_playback_t *playback);

/// Recording times of every chat utterance in journal order; caller frees.
uint64_t *mano_playback_utterance_times_ms(const mano_playback_t *playback,
                                           size_t *out_count);

bool mano_playback_paused(const mano_playback_t *playback);
void mano_playback_set_paused(mano_playback_t *playback, bool value);
void mano_playback_toggle_paused(mano_playback_t *playback);

/// Jumps the playhead; the new state is prepared on a worker.
void mano_playback_seek(mano_playback_t *playback, double seconds);

bool mano_playback_has_camera_scene(const mano_playback_t *playback);
int mano_playback_camera_scene(const mano_playback_t *playback);

void mano_playback_set_camera_scene(mano_playback_t *playback, bool has_scene,
                                    int scene);

/// True while a recorded voice is audible at the camera's scene.
bool mano_playback_voice_active(const mano_playback_t *playback);

/// Recording time of the utterance the dialog currently shows; zero while
/// nothing was heard.
uint64_t mano_playback_dialog_time_ms(const mano_playback_t *playback);

/// @return Borrowed manifest label shown in the window title bar.
const char *mano_playback_room_label(const mano_playback_t *playback);

void mano_playback_submit_move(mano_playback_t *playback, int scene);
void mano_playback_submit_teleport(mano_playback_t *playback, uint32_t target);

bool mano_playback_history_voice_available(const mano_playback_t *playback,
                                           uint32_t utterance);

void mano_playback_history_play_voice(mano_playback_t *playback,
                                      uint32_t utterance);

void mano_playback_history_stop_voice(mano_playback_t *playback);
bool mano_playback_history_voice_playing(const mano_playback_t *playback);

/// The package copy of a recorded item image, empty when absent; caller frees.
char *mano_playback_item_image_path(const mano_playback_t *playback,
                                    const uint8_t hash[32]);

#endif // MANO_GAME_RECORDING_PLAYBACK_H
