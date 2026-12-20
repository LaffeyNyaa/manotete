#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numeric>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/net/session.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::core::spring_step;
using engine::ui::button_style;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::uniform_corners;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

/// The conversation pane lays chat bubbles out: a reply of the bot sits on
/// the left, the messages it heard on the right, and the tool traffic and
/// the room events the bot observed between them become centered gray lines
/// instead of bubbles.
constexpr float bots_line_gap = 12.0F;

constexpr std::size_t bots_page_size = 20;

/// A bubble reaches at most this share of the lines area across.
constexpr float bots_bubble_share = 0.7F;

constexpr float bots_bubble_padding_x = 12.0F;
constexpr float bots_bubble_padding_y = 8.0F;
constexpr float bots_bubble_name_gap = 2.0F;

/// How close to the pane bottom the scroll still counts as reading the newest
/// page, so a line that arrives keeps the view pinned there.
constexpr float bots_bottom_slack = engine::ui::wheel_step;

/// Text styles of the conversation pane, built once per frame so the layout
/// pass and the draw pass always measure with the same faces.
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
        text_align::Left, 0.0F);

    styles.reply.wrap = true;

    styles.heard = engine::ui::make_text_style(
        theme::body_size, theme::body_text.scaled_alpha(opacity),
        text_align::Left, 0.0F);

    styles.heard.wrap = true;

    styles.notice = engine::ui::make_text_style(
        theme::small_size, theme::body_text.scaled_alpha(opacity),
        text_align::Center, 0.0F);

    styles.notice.wrap = true;

    styles.name = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Left, 0.0F);

    styles.name.ellipsis = true;

    styles.system = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Center, 0.0F);

    styles.system.wrap = true;

    return styles;
}

/// One conversation row laid out: which side its bubble sits on, the optional
/// speaker name above it, the text geometry the draw pass needs, and the
/// ordinal whose appear age the draw pass reads fresh each frame.
/// Whether a row renders as a plain centered gray line instead of a bubble:
/// the tool traffic and the room events the bot observed all read as system
/// output the pane shows verbatim.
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

/// The age of one entry's appear animation, or a settled age when the entry
/// is not animating, so history pages and already-seen ordinals draw in
/// place.
float bot_appear_age(const bot_window_view &view, std::uint32_t ordinal) {
    const auto found = view.appear.find(ordinal);
    return found == view.appear.end() ? bots_appear_seconds : found->second;
}

/// The base style of a bubble row: the replies read as the bot, the centered
/// situational rows and notices in their small face, everything else heard.
const text_style &bot_bubble_style(const bot_row_layout &row,
                                   const bot_row_styles &styles) {
    if (bot_row_left(row.kind)) {
        return styles.reply;
    }

    return bot_row_centered(row.kind) ? styles.notice : styles.heard;
}

/// Lays out one conversation row: a reply becomes a left bubble, the messages
/// the bot heard right ones with the situational prompts and notices among
/// them in a centered small face, and the tool traffic and observed room
/// events plain centered lines. The row height includes the gap below it.
bot_row_layout bot_layout_row(frame_state &frame, const bot_view_entry &entry,
                              std::string_view bot_name,
                              const bot_row_styles &styles, float area_width) {
    bot_row_layout row;
    row.kind = entry.kind;
    row.ordinal = entry.ordinal;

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

    // A heard line already names its speaker in the composed text, so only
    // the replies keep a name label above the bubble.
    if (left) {
        row.name.assign(
            entry.speaker.empty() ? bot_name : std::string_view(entry.speaker));
    }

    const text_style &style = bot_bubble_style(row, styles);

    const float max_width =
        (area_width * bots_bubble_share) - (bots_bubble_padding_x * 2.0F);

    const float single = frame.text->measure(row.text, style);

    // A point of slack keeps the measured height and the drawn box on the
    // same line count when the text fills the bubble exactly.
    row.width = single <= max_width ? single + 1.0F : max_width;

    row.text_height = frame.text->measure_height(row.text, style, row.width);

    row.height =
        row.text_height + (bots_bubble_padding_y * 2.0F) + bots_line_gap;

    if (!row.name.empty()) {
        row.name_height =
            frame.text->measure_height(row.name, styles.name, area_width);

        row.height += row.name_height + bots_bubble_name_gap;
    }

    return row;
}

/// Draws one laid-out conversation row with its top at `area.y`; a row still
/// appearing fades in and slides up on top of the pane's own opacity, while
/// the system lines stay the raw display text they arrived as.
void bot_draw_row(frame_state &frame, const bot_row_layout &row,
                  const bot_row_styles &styles, const rect &area,
                  float opacity) {
    const corners radius = uniform_corners(theme::control_radius);
    float y = area.y;

    // The bubble fills read the pane's opacity directly, so they multiply
    // the row's fade-in in at once.
    const float tone = opacity * row.appear_alpha;

    y += row.appear_slide;

    if (bot_row_system(row.kind)) {
        text_style style = styles.system;
        style.tint = style.tint.scaled_alpha(row.appear_alpha);

        frame.text->draw(
            *frame.draw, row.text,
            {.x = area.x, .y = y, .w = area.w, .h = row.text_height}, style);

        return;
    }

    const bool left = bot_row_left(row.kind);

    if (!row.name.empty()) {
        text_style name_style = styles.name;
        name_style.tint = name_style.tint.scaled_alpha(row.appear_alpha);

        frame.text->draw(
            *frame.draw, row.name,
            {.x = area.x, .y = y, .w = area.w, .h = row.name_height},
            name_style);

        y += row.name_height + bots_bubble_name_gap;
    }

    const float bubble_width = row.width + (bots_bubble_padding_x * 2.0F);

    const rect bubble{
        .x = left ? area.x : area.right() - bubble_width,
        .y = y,
        .w = bubble_width,
        .h = row.text_height + (bots_bubble_padding_y * 2.0F),
    };

    if (left) {
        frame.draw->fill_rounded(bubble, theme::dialog.scaled_alpha(tone),
                                 radius);

        frame.draw->stroke(bubble, theme::border.scaled_alpha(tone), radius,
                           theme::stroke);
    } else {
        frame.draw->fill_rounded(bubble, theme::selected.scaled_alpha(tone),
                                 radius);

        frame.draw->stroke(bubble, theme::border_strong.scaled_alpha(tone),
                           radius, theme::stroke);
    }

    const float text_x =
        left ? bubble.x + bots_bubble_padding_x
             : bubble.right() - bots_bubble_padding_x - row.width;

    text_style style = bot_bubble_style(row, styles);
    style.tint = style.tint.scaled_alpha(row.appear_alpha);

    frame.text->draw(*frame.draw, row.text,
                     {
                         .x = text_x,
                         .y = y + bots_bubble_padding_y,
                         .w = row.width,
                         .h = row.text_height,
                     },
                     style);
}

/// The centered gray hint a conversation pane with no lines shows, so an
/// empty pane reads as an empty conversation instead of a broken one.
void draw_conversation_hint(frame_state &frame, const rect &pane,
                            float opacity) {
    label(frame, pane, engine::i18n::tr(key::botsConversationEmpty),
          theme::small_size, theme::secondary.scaled_alpha(opacity),
          text_align::Center);
}
} // namespace

void draw_conversation_empty(frame_state &frame, const rect &pane,
                             float opacity) {
    draw_pane_face(frame, pane, opacity);
    draw_conversation_hint(frame, pane, opacity);
}

float draw_history_more(frame_state &frame, const net::bot_info &bot,
                        bot_window_view &view, const rect &log_box, float top,
                        bool ready, float opacity, play::driver *driver) {
    const std::string_view more_label = engine::i18n::tr(key::botsViewMore);

    if (bot.log_complete || (view.entries.empty() && view.newest_requested)) {
        return top;
    }

    const rect more_box = button_box(
        frame, {.x = log_box.x, .y = top}, more_label,
        {.size = theme::small_size, .height = engine::ui::row_height});

    button_style more_style;
    more_style.font_size = theme::small_size;
    more_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("play-bots-more"), more_box,
                           more_label, more_style) &&
        ready && driver != nullptr) {
        // The oldest line still loaded marks where the older page starts;
        // duplicate answers dedupe by ordinal, so a double press costs
        // nothing but a repeated transfer.
        view.pages += 1;

        driver->request_bot_history({
            .player_id = bot.player_id,
            .ordinal = view.entries.empty() ? bots_no_ordinal
                                            : view.entries.front().ordinal,
        });
    }

    return more_box.bottom() + bots_line_gap;
}

void draw_conversation(frame_state &frame, const net::bot_info &bot,
                       bot_window_view &view, const rect &pane, bool ready,
                       float opacity, play::driver *driver) {
    draw_pane_face(frame, pane, opacity);

    const rect log_box{
        .x = pane.x + bots_text_padding,
        .y = pane.y + bots_text_padding,
        .w = pane.w - (bots_text_padding * 2.0F),
        .h = pane.h - (bots_text_padding * 2.0F),
    };

    float y = log_box.y;

    y = draw_history_more(frame, bot, view, log_box, y, ready, opacity, driver);

    const rect lines_box{
        .x = log_box.x,
        .y = y,
        .w = log_box.w,
        .h = log_box.bottom() - y,
    };

    const widget_id lines_id = widget_key("play-bots-lines");

    if (view.entries.empty()) {
        draw_conversation_hint(frame, pane, opacity);
        return;
    }

    const std::size_t loaded =
        bots_page_size +
        (bots_page_size * static_cast<std::size_t>(std::max(0, view.pages)));

    const std::size_t shown = std::min(view.entries.size(), loaded);

    const std::size_t first = view.entries.size() - shown;

    // A line that arrives while the pane already sat at its bottom keeps the
    // view pinned there; the older pages "view more" prepends must not yank
    // the admin away from the newest lines.
    bool follow = view.entries.back().ordinal != view.newest_seen &&
                  (view.maximum_seen <= 0.0F ||
                   view.scroll_target + bots_bottom_slack >= view.maximum_seen);

    // The pane owns the wheel over its bubbles even while the lines fit, or
    // the page underneath the modal would scroll through it.
    if (frame.interactive && !frame.blocked && frame.hot(lines_box) &&
        frame.wheel != 0.0F && !frame.wheel_used) {
        view.scroll_target -= frame.wheel * engine::ui::wheel_step;
        frame.wheel_used = true;

        if (frame.wheel > 0.0F) {
            follow = false;
        }
    }

    // One finger drives exactly one surface: the lines pan only while no other
    // region holds the touch, and they take it themselves, so a drag started
    // here cannot also scroll a list underneath the window or move a thumb.
    if (frame.interactive && !frame.blocked && frame.hot(lines_box) &&
        frame.touch.panning &&
        !engine::ui::widget_detail::finger_taken(frame, lines_id)) {
        view.scroll_target -= frame.touch.pan_delta.y;
        frame.touch_capture = lines_id;
        follow = false;
    }

    const bot_row_styles styles = bot_row_styles_for(opacity);

    std::uint64_t layout_key = engine::core::fnv1a(engine::i18n::language());

    layout_key = engine::core::fnv1a(bot.character_name, layout_key);

    layout_key = engine::core::fnv1a_bytes(&lines_box.w, sizeof(lines_box.w),
                                           {layout_key});

    layout_key = engine::core::fnv1a_bytes(&frame.scale, sizeof(frame.scale),
                                           {layout_key});

    layout_key = engine::core::fnv1a_bytes(
        &view.entries_revision, sizeof(view.entries_revision), {layout_key});

    const int pages = view.pages;
    layout_key = engine::core::fnv1a_bytes(&pages, sizeof(pages), {layout_key});

    if (!view.layout_valid || view.layout_key != layout_key ||
        view.rows.size() != shown) {
        view.rows.clear();
        view.rows.reserve(shown);

        std::ranges::transform(
            std::views::drop(view.entries, static_cast<std::ptrdiff_t>(first)),
            std::back_inserter(view.rows), [&](const bot_view_entry &entry) {
                return bot_layout_row(frame, entry, bot.character_name, styles,
                                      lines_box.w);
            });

        view.layout_key = layout_key;
        view.layout_valid = true;
    }

    const float content_height =
        std::accumulate(view.rows.begin(), view.rows.end(), 0.0F,
                        [](float total, const bot_row_layout &row) {
                            return total + row.height;
                        });

    const float maximum = std::max(0.0F, content_height - lines_box.h);

    view.scroll_target = std::clamp(view.scroll_target, 0.0F, maximum);

    if (follow) {
        view.scroll_target = maximum;
    }

    // A pane that has not laid its content out yet snaps to its target
    // instead of gliding through the whole conversation when it opens.
    if (view.maximum_seen <= 0.0F) {
        view.scroll_offset = view.scroll_target;
        view.scroll_velocity = 0.0F;
    } else {
        view.scroll_offset = spring_step(
            view.scroll_offset, view.scroll_velocity, view.scroll_target,
            {.delta_time = frame.dt, .omega = bots_spring_omega});

        view.scroll_offset = std::clamp(view.scroll_offset, 0.0F, maximum);
    }

    view.newest_seen = view.entries.back().ordinal;
    view.maximum_seen = maximum;

    frame.draw->push_clip(lines_box);

    float ly = lines_box.y - view.scroll_offset;

    for (bot_row_layout &row : view.rows) {
        const float age = bot_appear_age(view, row.ordinal);

        row.appear_alpha = bots_appear_alpha(age);
        row.appear_slide = bots_appear_offset(age);

        const float row_y = ly + row.appear_slide;

        if (row_y + row.height >= lines_box.y && row_y <= lines_box.bottom()) {
            const rect row_box{
                .x = lines_box.x,
                .y = row_y,
                .w = lines_box.w,
                .h = lines_box.h,
            };

            bot_draw_row(frame, row, styles, row_box, opacity);
        }

        ly += row.height;
    }

    frame.draw->pop_clip();
}
} // namespace manotete::game::ui
