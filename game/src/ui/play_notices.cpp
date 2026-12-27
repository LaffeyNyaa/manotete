#include <algorithm>
#include <cstddef>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_notice_stack.h"
#include "manotete/game/ui/play_notices_view.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view_types.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using notice_phase = play_notice::phase;

/// The band the stack may take out of the screen: a notice names something that
/// happened while the player watches the stage, and a wall of them buries the
/// dialog box and the chat row and says nothing anyone can act on.
constexpr float notice_height_share = 0.30F;

constexpr float notice_top_margin = 12.0F;
} // namespace

void play_view::draw_play_notices(core::game &game, frame &frame) {
    play_view &state = *this;

    if (game.active_play_room() == nullptr) {
        return;
    }

    state.refresh_notices(game);

    for (play_notice &notice : state.notices()) {
        play_notice_stack::advance(notice, frame.metrics().dt());
    }

    play_notice_stack::limit(state.notices());

    std::erase_if(state.notices(), [](const play_notice &notice) {
        return notice.current_phase == notice_phase::Done;
    });

    const std::vector<play_notice_stack::notice_measure> measures =
        play_notice_stack::measure(frame, state.notices());

    // Both limits hand their lines to the fade out from the top: how many the
    // screen keeps, and how much of it their text may take.
    play_notice_stack::trim(state.notices(), measures,
                            static_cast<float>(frame.metrics().dp_height()) *
                                notice_height_share);

    float next_y = notice_top_margin;

    for (std::size_t index = 0; index < state.notices().size(); ++index) {
        play_notice_stack::layout(frame, state.notices().at(index),
                                  measures.at(index), next_y);
    }
}
} // namespace manotete::game::ui
