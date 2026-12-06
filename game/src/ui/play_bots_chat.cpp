#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widget_common.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/net/session.h"
#include "mano/game/ui/play_shared.h"
#include "mano/game/ui/screen.h"

namespace mano::game::ui {
namespace {

using engine::ui::button_style;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

/** The conversation pane lays chat bubbles out: a reply of the bot sits on
    the left, the messages it heard on the right, and the tool traffic and
    the room events the bot observed between them become centered gray lines
    instead of bubbles. */
constexpr float bots_line_gap = 12.0f;

constexpr std::size_t bots_page_size = 20;

/** A bubble reaches at most this share of the lines area across. */
constexpr float bots_bubble_share = 0.7f;

constexpr float bots_bubble_padding_x = 12.0f;
constexpr float bots_bubble_padding_y = 8.0f;
constexpr float bots_bubble_name_gap = 2.0f;

/** How close to the pane bottom the scroll still counts as reading the newest
    page, so a line that arrives keeps the view pinned there. */
constexpr float bots_bottom_slack = engine::ui::wheel_step;

/** Text styles of the conversation pane, built once per frame so the layout
    pass and the draw pass always measure with the same faces. */
struct bot_row_styles {
    text_style reply;
    text_style heard;
    text_style notice;
    text_style name;
    text_style system;
};

bot_row_styles bot_row_styles_for(float opacity) {
    bot_row_styles styles;

    styles.reply = engine::ui::make_text_style(
        theme::body_size, theme::body_text.scaled_alpha(opacity),
        text_align::Left, 0.0f);

    styles.reply.wrap = true;

    styles.heard = engine::ui::make_text_style(
        theme::body_size, theme::on_accent.scaled_alpha(opacity),
        text_align::Left, 0.0f);

    styles.heard.wrap = true;

    styles.notice = engine::ui::make_text_style(
        theme::small_size, theme::on_accent.scaled_alpha(opacity),
        text_align::Center, 0.0f);

    styles.notice.wrap = true;

    styles.name = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Left, 0.0f);

    styles.name.ellipsis = true;

    styles.system = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Center, 0.0f);

    styles.system.wrap = true;

    return styles;
}

/** One conversation row laid out: which side its bubble sits on, the optional
    speaker name above it, the text geometry the draw pass needs, and how far
    the row still is into its appear animation. */
struct bot_row_layout {
    net::bot_entry_kind kind = net::bot_entry_kind::Situational;
    std::string_view name;
    std::string_view text;
    float width = 0.0f;
    float text_height = 0.0f;
    float name_height = 0.0f;
    float height = 0.0f;

    /** The opacity the row still fades in with and how far below its place it
        still sits; settled rows read 1 and 0. */
    float appear_alpha = 1.0f;

    float appear_slide = 0.0f;
};

/** Whether a row renders as a plain centered gray line instead of a bubble:
    the tool traffic and the room events the bot observed all read as system
    output the pane shows verbatim. */
bool bot_row_system(net::bot_entry_kind kind) {
    return kind == net::bot_entry_kind::ToolCall ||
           kind == net::bot_entry_kind::ToolResult ||
           kind == net::bot_entry_kind::Observed;
}

bool bot_row_left(net::bot_entry_kind kind) {
    return kind == net::bot_entry_kind::Reply;
}

bool bot_row_centered(net::bot_entry_kind kind) {
    return kind == net::bot_entry_kind::Situational ||
           kind == net::bot_entry_kind::Notice;
}

/** Advances one critically damped spring toward `target` with the stage
    sprites' integration, so pane motion never overshoots and never depends
    on the frame rate. */
void spring_toward(float &current, float &velocity, float target, float dt) {
    const float omega = bots_spring_omega;

    const float offset = current - target;
    const float decay = std::exp(-omega * dt);

    const float impulse = (velocity + omega * offset) * dt;

    current = target + (offset + impulse) * decay;
    velocity = (velocity - omega * impulse) * decay;

    if (std::fabs(current - target) < 0.0005f && std::fabs(velocity) < 0.005f) {
        current = target;
        velocity = 0.0f;
    }
}

/** The age of one entry's appear animation, or a settled age when the entry
    is not animating, so history pages and already-seen ordinals draw in
    place. */
float bot_appear_age(const bot_window_view &view, std::uint32_t ordinal) {
    const auto found = view.appear.find(ordinal);

    return found == view.appear.end() ? bots_appear_seconds : found->second;
}

/** The base style of a bubble row: the replies read as the bot, the centered
    situational rows and notices in their small face, everything else heard. */
const text_style &bot_bubble_style(const bot_row_layout &row,
                                   const bot_row_styles &styles) {
    if (bot_row_left(row.kind)) {
        return styles.reply;
    }

    return bot_row_centered(row.kind) ? styles.notice : styles.heard;
}

/** Lays out one conversation row: a reply becomes a left bubble, the messages
    the bot heard right ones with the situational prompts and notices among
    them in a centered small face, and the tool traffic and observed room
    events plain centered lines. The row height includes the gap below it. */
bot_row_layout bot_layout_row(frame_state &frame, const bot_view_entry &entry,
                              std::string_view bot_name,
                              const bot_row_styles &styles, float area_width,
                              float appear_age) {
    bot_row_layout row;
    row.kind = entry.kind;
    row.appear_alpha = bots_appear_alpha(appear_age);
    row.appear_slide = bots_appear_offset(appear_age);

    if (bot_row_system(row.kind)) {
        row.text = entry.text;
        row.width = area_width;

        row.text_height =
            frame.text->measure_height(entry.text, styles.system, area_width);

        row.height = row.text_height + bots_line_gap;

        return row;
    }

    const bool left = bot_row_left(row.kind);

    row.text = row.kind == net::bot_entry_kind::Notice
                   ? engine::i18n::tr(entry.text)
                   : std::string_view(entry.text);

    /** A heard line already names its speaker in the composed text, so only
        the replies keep a name label above the bubble. */
    if (left) {
        row.name =
            entry.speaker.empty() ? bot_name : std::string_view(entry.speaker);
    }

    const text_style &style = bot_bubble_style(row, styles);

    const float max_width =
        area_width * bots_bubble_share - bots_bubble_padding_x * 2.0f;

    const float single = frame.text->measure(row.text, style);

    /** A point of slack keeps the measured height and the drawn box on the
        same line count when the text fills the bubble exactly. */
    row.width = single <= max_width ? single + 1.0f : max_width;

    row.text_height = frame.text->measure_height(row.text, style, row.width);

    row.height = row.text_height + bots_bubble_padding_y * 2.0f + bots_line_gap;

    if (!row.name.empty()) {
        row.name_height =
            frame.text->measure_height(row.name, styles.name, area_width);

        row.height += row.name_height + bots_bubble_name_gap;
    }

    return row;
}

/** Draws one laid-out conversation row with its top at `y`; a row still
    appearing fades in and slides up on top of the pane's own opacity, while
    the system lines stay the raw display text they arrived as. */
void bot_draw_row(frame_state &frame, const bot_row_layout &row,
                  const bot_row_styles &styles, const rect &area, float y,
                  float opacity) {
    const corners radius{theme::control_radius};

    /** The bubble fills read the pane's opacity directly, so they multiply
        the row's fade-in in at once. */
    const float tone = opacity * row.appear_alpha;

    y += row.appear_slide;

    if (bot_row_system(row.kind)) {
        text_style style = styles.system;
        style.tint = style.tint.scaled_alpha(row.appear_alpha);

        frame.text->draw(*frame.draw, row.text,
                         {area.x, y, area.w, row.text_height}, style);

        return;
    }

    const bool left = bot_row_left(row.kind);

    if (!row.name.empty()) {
        text_style name_style = styles.name;
        name_style.tint = name_style.tint.scaled_alpha(row.appear_alpha);

        frame.text->draw(*frame.draw, row.name,
                         {area.x, y, area.w, row.name_height}, name_style);

        y += row.name_height + bots_bubble_name_gap;
    }

    const float bubble_width = row.width + bots_bubble_padding_x * 2.0f;

    const rect bubble{left ? area.x : area.right() - bubble_width, y,
                      bubble_width,
                      row.text_height + bots_bubble_padding_y * 2.0f};

    if (left) {
        frame.draw->fill_rounded(bubble, theme::dialog_top.scaled_alpha(tone),
                                 radius);

        frame.draw->stroke(bubble, theme::border.scaled_alpha(tone), radius,
                           theme::stroke);
    } else {
        frame.draw->fill_gradient(
            bubble, theme::accent_gradient_top.scaled_alpha(tone),
            theme::accent_gradient_bottom.scaled_alpha(tone), radius);
    }

    const float text_x =
        left ? bubble.x + bots_bubble_padding_x
             : bubble.right() - bots_bubble_padding_x - row.width;

    text_style style = bot_bubble_style(row, styles);
    style.tint = style.tint.scaled_alpha(row.appear_alpha);

    frame.text->draw(
        *frame.draw, row.text,
        {text_x, y + bots_bubble_padding_y, row.width, row.text_height}, style);
}

/** The face of the conversation pane: the panel fill and border both the live
    conversation and its empty shell draw, so the right half of the window
    keeps its outline however empty it is. */
void draw_conversation_face(frame_state &frame, const rect &pane,
                            float opacity) {
    const corners radius{theme::card_radius};

    frame.draw->fill_rounded(pane, theme::control.scaled_alpha(opacity),
                             radius);

    frame.draw->stroke(pane, theme::border.scaled_alpha(opacity), radius,
                       theme::stroke);
}

/** The centered gray hint a conversation pane with no lines shows, so an
    empty pane reads as an empty conversation instead of a broken one. */
void draw_conversation_hint(frame_state &frame, const rect &pane,
                            float opacity) {
    label(frame, pane, engine::i18n::tr(key::botsConversationEmpty),
          theme::small_size, theme::secondary.scaled_alpha(opacity),
          text_align::Center);
}

} // namespace

void draw_conversation_empty(frame_state &frame, const rect &pane,
                             float opacity) {
    draw_conversation_face(frame, pane, opacity);
    draw_conversation_hint(frame, pane, opacity);
}

void draw_conversation(net::session &session_data, frame_state &frame,
                       const net::bot_info &bot, bot_window_view &view,
                       const rect &pane, bool ready, float opacity) {
    draw_conversation_face(frame, pane, opacity);

    const rect log_box{pane.x + bots_text_padding, pane.y + bots_text_padding,
                       pane.w - bots_text_padding * 2.0f,
                       pane.h - bots_text_padding * 2.0f};

    float y = log_box.y;

    const std::string_view more_label = engine::i18n::tr(key::botsViewMore);

    const bool more_visible =
        !bot.log_complete && !(view.entries.empty() && view.newest_requested);

    if (more_visible) {
        const rect more_box =
            button_box(frame, {log_box.x, y}, more_label, theme::small_size,

                       engine::ui::row_height);

        button_style more_style;
        more_style.font_size = theme::small_size;
        more_style.alpha = opacity;

        if (engine::ui::button(frame, widget_key("play-bots-more"), more_box,
                               more_label, more_style) &&
            ready) {
            /** The oldest line still loaded marks where the older page starts;
                duplicate answers dedupe by ordinal, so a double press costs
                nothing but a repeated transfer. */
            view.pages += 1;

            net::send_bot_history_request(session_data, bot.player_id,
                                          view.entries.empty()
                                              ? bots_no_ordinal
                                              : view.entries.front().ordinal);
        }

        y = more_box.bottom() + bots_line_gap;
    }

    const rect lines_box{log_box.x, y, log_box.w, log_box.bottom() - y};

    if (view.entries.empty()) {
        draw_conversation_hint(frame, pane, opacity);

        return;
    }

    const std::size_t loaded =
        bots_page_size +
        bots_page_size * static_cast<std::size_t>(std::max(0, view.pages));

    const std::size_t shown = std::min(view.entries.size(), loaded);

    const std::size_t first = view.entries.size() - shown;

    /** A line that arrives while the pane already sat at its bottom keeps the
        view pinned there; the older pages "view more" prepends must not yank
        the admin away from the newest lines. */
    bool follow = view.entries.back().ordinal != view.newest_seen &&
                  (view.maximum_seen <= 0.0f ||
                   view.scroll_target + bots_bottom_slack >= view.maximum_seen);

    /** The pane owns the wheel over its bubbles even while the lines fit, or
        the page underneath the modal would scroll through it. */
    if (frame.interactive && !frame.blocked && frame.hot(lines_box) &&
        frame.wheel != 0.0f && !frame.wheel_used) {
        view.scroll_target -= frame.wheel * engine::ui::wheel_step;
        frame.wheel_used = true;

        if (frame.wheel > 0.0f) {
            follow = false;
        }
    }

    if (frame.interactive && !frame.blocked && frame.hot(lines_box) &&
        frame.touch.panning) {
        view.scroll_target -= frame.touch.pan_delta.y;
        follow = false;
    }

    const bot_row_styles styles = bot_row_styles_for(opacity);

    std::vector<bot_row_layout> rows;
    rows.reserve(shown);

    float content_height = 0.0f;

    for (std::size_t index = first; index < view.entries.size(); ++index) {
        const bot_view_entry &entry = view.entries[index];

        rows.push_back(bot_layout_row(frame, entry, bot.character_name, styles,
                                      lines_box.w,
                                      bot_appear_age(view, entry.ordinal)));

        content_height += rows.back().height;
    }

    const float maximum = std::max(0.0f, content_height - lines_box.h);

    view.scroll_target = std::clamp(view.scroll_target, 0.0f, maximum);

    if (follow) {
        view.scroll_target = maximum;
    }

    /** A pane that has not laid its content out yet snaps to its target
        instead of gliding through the whole conversation when it opens. */
    if (view.maximum_seen <= 0.0f) {
        view.scroll_offset = view.scroll_target;
        view.scroll_velocity = 0.0f;
    } else {
        spring_toward(view.scroll_offset, view.scroll_velocity,
                      view.scroll_target, frame.dt);

        view.scroll_offset = std::clamp(view.scroll_offset, 0.0f, maximum);
    }

    view.newest_seen = view.entries.back().ordinal;
    view.maximum_seen = maximum;

    frame.draw->push_clip(lines_box);

    float ly = lines_box.y - view.scroll_offset;

    for (const bot_row_layout &row : rows) {
        const float row_y = ly + row.appear_slide;

        if (row_y + row.height >= lines_box.y && row_y <= lines_box.bottom()) {
            bot_draw_row(frame, row, styles, lines_box, row_y, opacity);
        }

        ly += row.height;
    }

    frame.draw->pop_clip();
}

} // namespace mano::game::ui
