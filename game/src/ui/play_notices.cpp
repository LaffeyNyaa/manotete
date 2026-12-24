#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_notices_view.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using notice_phase = play_notice::phase;
constexpr float notice_fade_in_seconds = 0.25F;
constexpr float notice_hold_seconds = 3.0F;
constexpr float notice_fade_out_seconds = 0.3F;
constexpr float notice_fade_in_speed = 1.0F / notice_fade_in_seconds;
constexpr float notice_fade_out_speed = 1.0F / notice_fade_out_seconds;
constexpr float notice_y_rate = 12.0F;
constexpr float notice_top_margin = 12.0F;
constexpr float notice_gap = 8.0F;
constexpr float notice_padding_x = 12.0F;
constexpr float notice_padding_y = 8.0F;
constexpr float notice_width_share = 0.70F;
constexpr std::size_t notice_limit = 5;

/// The band the stack may take out of the screen: a notice names something that
/// happened while the player watches the stage, and a wall of them buries the
/// dialog box and the chat row and says nothing anyone can act on.
constexpr float notice_height_share = 0.30F;

bool notice_live(const play_notice &notice) {
    return notice.current_phase == notice_phase::FadeIn ||
           notice.current_phase == notice_phase::Hold;
}

/// Frame-drawing and state-mutating helpers for the play notices module.
struct notice_measure;

struct play_notices_local {
    static void advance_notice(play_notice &notice, float dt);
    static void limit_notices(std::vector<play_notice> &notices);

    static notice_measure measure_notice(frame &frame,
                                         const play_notice &notice);

    static std::vector<notice_measure>
    measure_notices(frame &frame, const std::vector<play_notice> &notices);

    static void trim_notices(std::vector<play_notice> &notices,
                             const std::vector<notice_measure> &measures,
                             float budget);

    static void layout_notice(frame &frame, play_notice &notice,
                              const notice_measure &measure, float &next_y);
};

void play_notices_local::advance_notice(play_notice &notice, float dt) {
    switch (notice.current_phase) {
    case notice_phase::FadeIn:
        notice.alpha = engine::core::approach(
            notice.alpha, {.target = 1.0F, .speed = notice_fade_in_speed}, dt);

        if (notice.alpha >= 1.0F) {
            notice.current_phase = notice_phase::Hold;
            notice.hold = 0.0F;
        }

        break;

    case notice_phase::Hold:
        notice.hold += dt;

        if (notice.hold >= notice_hold_seconds) {
            notice.current_phase = notice_phase::FadeOut;
        }

        break;

    case notice_phase::FadeOut:
        notice.alpha = engine::core::approach(
            notice.alpha, {.target = 0.0F, .speed = notice_fade_out_speed}, dt);

        if (notice.alpha <= 0.0F) {
            notice.current_phase = notice_phase::Done;
        }

        break;

    case notice_phase::Done:
        break;
    }
}

void play_notices_local::limit_notices(std::vector<play_notice> &notices) {
    auto live = static_cast<std::size_t>(
        std::count_if(notices.begin(), notices.end(), notice_live));

    for (play_notice &notice : notices) {
        if (live <= notice_limit) {
            break;
        }

        if (notice_live(notice)) {
            notice.current_phase = notice_phase::FadeOut;
            --live;
        }
    }
}

text_style notice_style(float alpha) {
    text_style style;
    style.size = engine::ui::theme::small_size;
    style.tint = engine::ui::theme::body_text.scaled_alpha(alpha);
    style.align = text_align::Left;
    style.wrap = true;

    return style;
}

/// A notice's box, measured before any of them is placed: the stack can only be
/// trimmed against heights that are already known.
struct notice_measure {
    float inner_width = 0.0F;
    float text_height = 0.0F;
    float box_width = 0.0F;
    float box_height = 0.0F;
};

notice_measure play_notices_local::measure_notice(frame &frame,
                                                  const play_notice &notice) {
    const text_style style = notice_style(notice.alpha);

    const float text_width =
        frame.surfaces().text().measure(notice.text, style);

    notice_measure measure;

    measure.box_width = std::min(
        static_cast<float>(frame.metrics().dp_width()) * notice_width_share,
        text_width + (notice_padding_x * 2.0F));

    measure.inner_width =
        std::max(1.0F, measure.box_width - (notice_padding_x * 2.0F));

    measure.text_height = frame.surfaces().text().measure_height(
        notice.text, style, measure.inner_width);

    measure.box_height = measure.text_height + (notice_padding_y * 2.0F);

    return measure;
}

std::vector<notice_measure>
play_notices_local::measure_notices(frame &frame,
                                    const std::vector<play_notice> &notices) {
    std::vector<notice_measure> measures;
    measures.reserve(notices.size());

    std::ranges::transform(notices, std::back_inserter(measures),
                           [&frame](const play_notice &notice) {
                               return play_notices_local::measure_notice(
                                   frame, notice);
                           });

    return measures;
}

/// The oldest notice still inside the band, counted from the newest down: the
/// newest one always keeps a place, or a single long line would say nothing.
/// @param measures Read-only std::vector<notice_measure> borrowed for the call.
/// @param budget Scalar value in budget, in the units of the surrounding
/// layout.
/// @return Computed count or index.
std::size_t first_notice_kept(const std::vector<notice_measure> &measures,
                              float budget) {
    if (measures.empty()) {
        return 0;
    }

    float taken = measures.back().box_height + notice_gap;

    for (std::size_t index = measures.size() - 1; index > 0; --index) {
        taken += measures.at(index - 1).box_height + notice_gap;

        if (taken > budget) {
            return index;
        }
    }

    return 0;
}

/// Hands the lines that fall out of the band to their fade out. They start at
/// the top like the ones the count limit drops, so what the player still has
/// time to read is always the most recent part of the room.
/// @param notices Borrowed std::vector<play_notice> supplied by the caller.
/// @param measures Read-only std::vector<notice_measure> borrowed for the call.
/// @param budget Scalar value in budget, in the units of the surrounding
/// layout.
/// @throws std::bad_alloc when allocating state or buffers.
void play_notices_local::trim_notices(
    std::vector<play_notice> &notices,
    const std::vector<notice_measure> &measures, float budget) {
    const std::size_t first = first_notice_kept(measures, budget);

    for (std::size_t index = 0; index < first; ++index) {
        if (notice_live(notices.at(index))) {
            notices.at(index).current_phase = notice_phase::FadeOut;
        }
    }
}

void play_notices_local::layout_notice(frame &frame, play_notice &notice,
                                       const notice_measure &measure,
                                       float &next_y) {
    const text_style style = notice_style(notice.alpha);

    float row_y = next_y;

    if (notice.y.has_value()) {
        row_y = engine::core::ease(notice.y.value(),
                                   {
                                       .target = next_y,
                                       .delta_time = frame.metrics().dt(),
                                       .rate = notice_y_rate,
                                   });
    }

    notice.y = row_y;

    next_y += measure.box_height + notice_gap;

    const rect box{
        .x = (static_cast<float>(frame.metrics().dp_width()) -
              measure.box_width) *
             0.5F,
        .y = row_y,
        .w = measure.box_width,
        .h = measure.box_height,
    };

    frame.surfaces().panel_surface(
        box,
        {
            .face = engine::ui::theme::panel.scaled_alpha(notice.alpha * 0.92F),
            .line = engine::ui::theme::border.scaled_alpha(notice.alpha),
            .radius = engine::ui::theme::card_radius,
        });

    const rect inner_box{
        .x = box.x + notice_padding_x,
        .y = box.y + notice_padding_y,
        .w = measure.inner_width,
        .h = measure.text_height,
    };

    frame.surfaces().text().draw(frame.surfaces().draw(), notice.text,
                                 inner_box, style);
}
} // namespace
  // namespace

void play_view::draw_play_notices(core::game &game, frame &frame) {
    play_view &state = *this;

    if (game.active_play_room() == nullptr) {
        return;
    }

    state.refresh_notices(game);

    for (play_notice &notice : state.notices()) {
        play_notices_local::advance_notice(notice, frame.metrics().dt());
    }

    play_notices_local::limit_notices(state.notices());

    std::erase_if(state.notices(), [](const play_notice &notice) {
        return notice.current_phase == notice_phase::Done;
    });

    const std::vector<notice_measure> measures =
        play_notices_local::measure_notices(frame, state.notices());

    // Both limits hand their lines to the fade out from the top: how many the
    // screen keeps, and how much of it their text may take.
    play_notices_local::trim_notices(
        state.notices(), measures,
        static_cast<float>(frame.metrics().dp_height()) * notice_height_share);

    float next_y = notice_top_margin;

    for (std::size_t index = 0; index < state.notices().size(); ++index) {
        play_notices_local::layout_notice(frame, state.notices().at(index),
                                          measures.at(index), next_y);
    }
}
} // namespace manotete::game::ui
