#include "manotete/game/ui/play_dialog_chat_row.h"

#include <string.h>

#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_shared.h"

#define MANO_PLAY_VOICE_HINT_HEIGHT 20.0F
#define MANO_PLAY_DIALOGUE_SHADOW_ALPHA_SHARE 0.65F

bool mano_play_dialog_chat_row_tone_available(const mano_game_t *game,
                                              const mano_play_room_t *room) {
    if (game == NULL || room == NULL) {
        return false;
    }

    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    if (driver == NULL || mano_play_driver_observer_mode(driver) ||
        !room->voice_tone) {
        return false;
    }

    const mano_play_player_t *self = mano_play_room_self_const(room);

    if (self == NULL || self->info.in_game == 0) {
        return false;
    }

    // A usable voice source is an imported sample for DashScope or a Fish
    // reference id when the room's speech stage is Fish.
    const char *sample =
        self->character.voice != NULL && self->character.voice[0] != '\0'
            ? self->character.voice
            : self->character.voice_rel;

    const bool has_sample = sample != NULL && sample[0] != '\0';

    const bool has_reference = self->character.fish_audio_voice != NULL &&
                               self->character.fish_audio_voice[0] != '\0';

    return room->voice_fish ? has_reference : has_sample;
}

bool mano_play_dialog_chat_row_preset_available(const mano_game_t *game,
                                                const mano_play_room_t *room) {
    if (game == NULL || room == NULL) {
        return false;
    }

    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    if (driver == NULL || mano_play_driver_observer_mode(driver)) {
        return false;
    }

    const mano_play_player_t *self = mano_play_room_self_const(room);

    return self != NULL && self->info.in_game != 0 && self->character.loaded &&
           self->character.presets.count != 0U;
}

void mano_play_dialog_chat_row_draw_voice_notice(const mano_play_room_t *room,
                                                 const mano_frame_t *frame,
                                                 mano_rect_t content,
                                                 float *text_bottom) {
    if (room == NULL || text_bottom == NULL) {
        return;
    }

    if (!(room->dialog_bot || room->dialog_voice) ||
        room->dialog_preset_voiced) {
        return;
    }

    const mano_rect_t hint_box = (mano_rect_t){
        .x = content.x,
        .y = *text_bottom - MANO_PLAY_VOICE_HINT_HEIGHT,
        .w = content.w,
        .h = MANO_PLAY_VOICE_HINT_HEIGHT,
    };

    mano_text_style_t hint_style =
        mano_make_text_style(15, mano_theme_secondary, MANO_TEXT_ALIGN_LEFT,
                             MANO_PLAY_VOICE_HINT_HEIGHT, MANO_FONT_FACE_BODY);

    const char *notice = mano_play_tr("playAiVoiceNotice");

    if (room->dialog_bot) {
        notice = mano_play_tr(room->dialog_voice ? "playAiTextVoiceNotice"
                                                 : "playAiTextNotice");
    }

    const size_t size = strlen(notice);

    mano_play_text_shadow(frame, notice, size, hint_box, &hint_style,
                          MANO_PLAY_DIALOGUE_SHADOW_ALPHA_SHARE);

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          notice, size, hint_box, &hint_style);

    *text_bottom = hint_box.y;
}
