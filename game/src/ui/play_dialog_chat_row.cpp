#include "manotete/game/ui/play_dialog_chat_row.h"

#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/text_shadow.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::text_style;
constexpr float voice_hint_height = 20.0F;
} // namespace

bool play_dialog_chat_row::tone_available(core::game &game,
                                          const play::room &room) {
    const play::driver *driver = game.active_play_driver();

    if (driver == nullptr || driver->observer_mode() || !room.voice_tone) {
        return false;
    }

    const play::player *self = room.self();

    if (self == nullptr || self->info.in_game == 0) {
        return false;
    }

    const std::string &sample = self->character.voice.empty()
                                    ? self->character.voice_rel
                                    : self->character.voice;

    return assets::voice_source_available({
        .provider = room.voice_fish ? engine::online::fishaudio_provider_id
                                    : std::string_view{},

        .sample = sample,
        .reference_id = self->character.fish_audio_voice,
    });
}

bool play_dialog_chat_row::preset_available(core::game &game,
                                            const play::room &room) {
    const play::driver *driver = game.active_play_driver();

    if (driver == nullptr || driver->observer_mode()) {
        return false;
    }

    const play::player *self = room.self();

    return self != nullptr && self->info.in_game != 0 &&
           self->character.loaded && !self->character.presets.empty();
}

void play_dialog_chat_row::draw_voice_notice(const play::room &room,
                                             frame &frame, const rect &content,
                                             float &text_bottom) {
    if (!(room.dialog_bot || room.dialog_voice) || room.dialog_preset_voiced) {
        return;
    }

    const rect hint_box{
        .x = content.x,
        .y = text_bottom - voice_hint_height,
        .w = content.w,
        .h = voice_hint_height,
    };

    text_style hint_style;
    hint_style.size = 15;
    hint_style.tint = engine::ui::theme::secondary;
    hint_style.line_height = voice_hint_height;

    std::string_view notice =
        engine::i18n::tr(engine::i18n::key::playAiVoiceNotice);

    if (room.dialog_bot) {
        notice = engine::i18n::tr(room.dialog_voice
                                      ? engine::i18n::key::playAiTextVoiceNotice
                                      : engine::i18n::key::playAiTextNotice);
    }

    text_shadow_helpers::draw_text_shadow(frame, notice, hint_box, hint_style,
                                          dialogue_shadow_alpha_share);

    frame.surfaces().text().draw(frame.surfaces().draw(), notice, hint_box,
                                 hint_style);

    text_bottom = hint_box.y;
}
} // namespace manotete::game::ui::detail
