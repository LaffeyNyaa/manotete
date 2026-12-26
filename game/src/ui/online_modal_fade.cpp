#include "manotete/game/ui/online_modal_fade.h"

#include <memory>

namespace manotete::game::ui::detail {
namespace {
constexpr float fade_speed = 8.0F;
} // namespace

void online_modal_fade::advance(frame &frame, online_config_modal &modal) {
    frame.approach(modal.fade,
                   engine::ui::glide{
                       .target = modal.closing || !modal.open ? 0.0F : 1.0F,
                       .speed = fade_speed,
                   });
}

void online_modal_fade::advance(frame &frame, online_voices_modal &modal) {
    frame.approach(modal.fade,
                   engine::ui::glide{
                       .target = modal.closing || !modal.open ? 0.0F : 1.0F,
                       .speed = fade_speed,
                   });

    frame.approach(modal.confirm_fade,
                   engine::ui::glide{
                       .target = modal.confirm_open ? 1.0F : 0.0F,
                       .speed = fade_speed,
                   });
}

void online_modal_fade::release(online_config_modal &modal) {
    modal.open = false;
    modal.closing = false;
    modal.fade = 0.0F;
    modal.provider_open = false;
    modal.model_open = false;
    modal.focus_request = false;
}

void online_modal_fade::cancel_jobs(online_voices_modal &modal) {
    for (std::unique_ptr<online_voice_job> &job : modal.jobs) {
        job->wanted = false;
    }
}

void online_modal_fade::release(online_voices_modal &modal) {
    online_modal_fade::cancel_jobs(modal);

    modal.open = false;
    modal.closing = false;
    modal.fade = 0.0F;
    modal.confirm_open = false;
    modal.confirm_fade = 0.0F;
    modal.api_key.clear();
    modal.ids.clear();
    modal.jobs.clear();
}
} // namespace manotete::game::ui::detail
