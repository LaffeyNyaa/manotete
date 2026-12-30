#ifndef MANO_GAME_PLAY_DRIVER_H
#define MANO_GAME_PLAY_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item.h"
#include "manotete/game/play/driver_types.h"

bool mano_play_driver_observer_mode(const mano_play_driver_t *driver);

bool mano_play_driver_can_speak(const mano_play_driver_t *driver);

uint32_t mano_play_driver_cooldown_remaining(const mano_play_driver_t *driver,
                                             uint64_t now_ms);

void mano_play_driver_submit_chat(const mano_play_driver_t *driver,
                                  const char *text, size_t text_size,
                                  mano_tts_tone_t tone);

void mano_play_driver_submit_move(const mano_play_driver_t *driver, int scene);

void mano_play_driver_submit_stand(const mano_play_driver_t *driver,
                                   uint32_t target);

void mano_play_driver_submit_expression(const mano_play_driver_t *driver,
                                        uint32_t index);

void mano_play_driver_submit_teleport(const mano_play_driver_t *driver,
                                      uint32_t target);

bool mano_play_driver_admin_available(const mano_play_driver_t *driver);

void mano_play_driver_submit_admin_login(const mano_play_driver_t *driver,
                                         const char *password,
                                         size_t password_size);

void mano_play_driver_submit_kick(const mano_play_driver_t *driver,
                                  uint32_t target);

bool mano_play_driver_history_voice_available(const mano_play_driver_t *driver,
                                              uint32_t utterance);

void mano_play_driver_play_history_voice(const mano_play_driver_t *driver,
                                         uint32_t utterance);

void mano_play_driver_stop_history_voice(const mano_play_driver_t *driver);

bool mano_play_driver_history_voice_playing(const mano_play_driver_t *driver);

mano_text_result_t
mano_play_driver_item_image_path(const mano_play_driver_t *driver,
                                 const uint8_t hash[MANO_ITEM_HASH_SIZE]);

/// @return The room-only capability view, or NULL when the driver feeds a
/// recording playback instead of a live room.
mano_play_room_driver_t *
mano_play_driver_as_room_driver(const mano_play_driver_t *driver);

#endif // MANO_GAME_PLAY_DRIVER_H
