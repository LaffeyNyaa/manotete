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
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/state.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;

using notice_phase = play_notice::phase;

constexpr float notice_fade_in_seconds = 0.25f;
constexpr float notice_hold_seconds = 3.0f;
constexpr float notice_fade_out_seconds = 0.3f;

constexpr float notice_fade_in_speed = 1.0f / notice_fade_in_seconds;
constexpr float notice_fade_out_speed = 1.0f / notice_fade_out_seconds;

constexpr float notice_y_rate = 12.0f;

constexpr float notice_top_margin = 12.0f;
constexpr float notice_gap = 8.0f;
constexpr float notice_padding_x = 12.0f;
constexpr float notice_padding_y = 8.0f;

constexpr float notice_width_share = 0.70f;
constexpr std::size_t notice_limit = 5;
constexpr int notice_text_size = 16;

/** The band the stack may take out of the screen: a notice names something that
    happened while the player watches the stage, and a wall of them buries the
    dialog box and the chat row and says nothing anyone can act on. */
constexpr float notice_height_share = 0.30f;

void consume_notices(core::state &game, play_state &state) {
    play::room *room = core::active_play_room(game);

    if (room == nullptr) {
        return;
    }

    auto pending =
        room->notices | std::views::filter([&state](const play::notice &event) {
            return event.generation > state.notice_cursor;
        });

    std::ranges::transform(pending, std::back_inserter(state.notices),
                           [&state](const play::notice &event) {
                               state.notice_cursor = event.generation;

                               play_notice notice;
                               notice.text = event.text;

                               return notice;
                           });
}

bool notice_live(const play_notice &notice) {
    return notice.current_phase == notice_phase::FadeIn ||
           notice.current_phase == notice_phase::Hold;
}

void advance_notice(play_notice &notice, float dt) {
    switch (notice.current_phase) {
    case notice_phase::FadeIn:
        notice.alpha = engine::core::approach(
            notice.alpha, {.target = 1.0f, .speed = notice_fade_in_speed}, dt);

        if (notice.alpha >= 1.0f) {
            notice.current_phase = notice_phase::Hold;
            notice.hold = 0.0f;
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
            notice.alpha, {.target = 0.0f, .speed = notice_fade_out_speed}, dt);

        if (notice.alpha <= 0.0f) {
            notice.current_phase = notice_phase::Done;
        }

        break;

    case notice_phase::Done:
        break;
    }
}

void limit_notices(std::vector<play_notice> &notices) {
    std::size_t live = static_cast<std::size_t>(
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
    style.size = notice_text_size;
    style.tint = engine::ui::theme::body_text.scaled_alpha(alpha);
    style.align = text_align::Left;
    style.wrap = true;

    return style;
}

/** A notice's box, measured before any of them is placed: the stack can only be
    trimmed against heights that are already known. */
struct notice_measure {
    float inner_width = 0.0f;
    float text_height = 0.0f;
    float box_width = 0.0f;
    float box_height = 0.0f;
};

notice_measure measure_notice(frame_state &frame, const play_notice &notice) {
    const text_style style = notice_style(notice.alpha);

    const float text_width = frame.text->measure(notice.text, style);

    notice_measure measure;

    measure.box_width =
        std::min(static_cast<float>(frame.dp_width) * notice_width_share,
                 text_width + (notice_padding_x * 2.0f));

    measure.inner_width =
        std::max(1.0f, measure.box_width - (notice_padding_x * 2.0f));

    measure.text_height =
        frame.text->measure_height(notice.text, style, measure.inner_width);

    measure.box_height = measure.text_height + (notice_padding_y * 2.0f);

    return measure;
}

std::vector<notice_measure>
measure_notices(frame_state &frame, const std::vector<play_notice> &notices) {
    std::vector<notice_measure> measures;
    measures.reserve(notices.size());

    std::ranges::transform(notices, std::back_inserter(measures),
                           [&frame](const play_notice &notice) {
                               return measure_notice(frame, notice);
                           });

    return measures;
}

/** The oldest notice still inside the band, counted from the newest down: the
    newest one always keeps a place, or a single long line would say nothing. */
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

/** Hands the lines that fall out of the band to their fade out. They start at
    the top like the ones the count limit drops, so what the player still has
    time to read is always the most recent part of the room. */
void trim_notices(std::vector<play_notice> &notices,
                  const std::vector<notice_measure> &measures, float budget) {
    const std::size_t first = first_notice_kept(measures, budget);

    for (std::size_t index = 0; index < first; ++index) {
        if (notice_live(notices.at(index))) {
            notices.at(index).current_phase = notice_phase::FadeOut;
        }
    }
}

void layout_notice(frame_state &frame, play_notice &notice,
                   const notice_measure &measure, float &next_y) {
    const text_style style = notice_style(notice.alpha);

    float row_y = next_y;

    if (notice.y.has_value()) {
        row_y = engine::core::ease(notice.y.value(), next_y, frame.dt,
                                   notice_y_rate);
    }

    notice.y = row_y;

    next_y += measure.box_height + notice_gap;

    const rect box{
        .x = (static_cast<float>(frame.dp_width) - measure.box_width) * 0.5f,
        .y = row_y,
        .w = measure.box_width,
        .h = measure.box_height,
    };

    frame.draw->fill_rounded(
        box, engine::ui::theme::panel.scaled_alpha(notice.alpha * 0.92f),
        engine::ui::uniform_corners(engine::ui::theme::card_radius));

    frame.draw->stroke(
        box, engine::ui::theme::border.scaled_alpha(notice.alpha),
        engine::ui::uniform_corners(engine::ui::theme::card_radius),
        engine::ui::theme::stroke);

    const rect inner_box{
        .x = box.x + notice_padding_x,
        .y = box.y + notice_padding_y,
        .w = measure.inner_width,
        .h = measure.text_height,
    };

    frame.text->draw(*frame.draw, notice.text, inner_box, style);
}
} // namespace

void draw_play_notices(core::state &game, frame_state &frame,
                       play_state &state) {
    if (core::active_play_room(game) == nullptr) {
        return;
    }

    consume_notices(game, state);

    for (play_notice &notice : state.notices) {
        advance_notice(notice, frame.dt);
    }

    limit_notices(state.notices);

    std::erase_if(state.notices, [](const play_notice &notice) {
        return notice.current_phase == notice_phase::Done;
    });

    const std::vector<notice_measure> measures =
        measure_notices(frame, state.notices);

    /** Both limits hand their lines to the fade out from the top: how many the
        screen keeps, and how much of it their text may take. */
    trim_notices(state.notices, measures,
                 static_cast<float>(frame.dp_height) * notice_height_share);

    float next_y = notice_top_margin;

    for (std::size_t index = 0; index < state.notices.size(); ++index) {
        layout_notice(frame, state.notices.at(index), measures.at(index),
                      next_y);
    }
}
} // namespace manotete::game::ui
