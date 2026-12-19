#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_bots_layout.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

constexpr float bots_window_width = 720.0F;
constexpr float bots_window_height = 520.0F;

constexpr float bots_list_width = 236.0F;

/// Least width a conversation pane needs before its wrapped lines still read
/// beside the roster; under it the window stacks its regions.
constexpr float bots_conversation_width = 220.0F;

constexpr float bots_split_width =
    bots_list_width + bots_pane_gap + bots_conversation_width;

/// Four rows of the roster: enough to pick from when the window stacks, while
/// the conversation keeps the rest of the body.
constexpr float bots_stacked_list_height =
    (4.0F * (engine::ui::row_height + bots_row_gap)) - bots_row_gap;

/// The gap between the list frame and the row of Add and Kick buttons under
/// it, so the buttons read as their own row instead of hugging the frame.
constexpr float bots_list_actions_gap = 12.0F;

constexpr int bots_status_size = 14;

/// The per-bot conversation copy stops growing here, the way the session log
/// does; older lines drop and the "view more" control can fetch them again.
constexpr std::size_t bots_view_limit = 2000;

/// The context token count as the footer reads it: plain below a thousand,
/// one decimal of K above, and a whole number of K without the decimal, so
/// 999 stays "999" while 1189 reads "1.2K" and 200000 reads "200K".
std::string bots_token_text(std::uint32_t tokens) {
    if (tokens < 1000U) {
        return std::to_string(tokens);
    }

    // Tenths of a K, rounded half up in integers, so the readout never
    // depends on the floating-point formatting locale.
    const std::uint32_t tenths = (tokens + 50U) / 100U;

    std::string text = std::to_string(tenths / 10U);

    if (tenths % 10U != 0U) {
        text += '.';
        text += static_cast<char>('0' + (tenths % 10U));
    }

    text += 'K';

    return text;
}

/// The footer repeats one composed line every frame while the panel stays
/// open, so the string waits behind the two counters and the language.
struct bots_stats_caption {
    static bots_stats_caption &instance() {
        static bots_stats_caption caption;
        return caption;
    }

    const std::string &text(std::uint32_t context_tokens,
                            std::uint32_t cache_permille) {
        const std::string_view code = engine::i18n::language();

        if (context_tokens != tokens || cache_permille != permille ||
            code != lang_code) {
            tokens = context_tokens;
            permille = cache_permille;
            lang_code = std::string(code);

            status_text = engine::i18n::format(
                key::botsStats, bots_token_text(context_tokens),
                std::to_string(cache_permille / 10U));
        }

        return status_text;
    }

    std::uint32_t tokens = 0;
    std::uint32_t permille = 0;
    std::string lang_code;
    std::string status_text;
};

std::string_view bot_status_label(net::bot_status status) {
    switch (status) {
    case net::bot_status::Thinking:
        return engine::i18n::tr(key::botsStatusThinking);
    case net::bot_status::Joined:
        return engine::i18n::tr(key::botsStatusJoined);
    default:
        return engine::i18n::tr(key::botsStatusWaitingSync);
    }
}

/// Merges the session log lines of one bot into the window's ordered copy, so
/// the pane keeps lines the shared log may later prune and never shows a line
/// twice. A line that arrives live, while the window watches this pane and
/// has already shown its newest, starts its appear animation here.
void merge_bot_lines(net::session &session_data, play_state &state,
                     std::uint32_t player_id, bool ready) {
    bot_window_view &view = state.bots_views[player_id];

    const std::size_t before = view.entries.size();

    for (const net::bot_log_entry &line : session_data.bot_log) {
        if (line.player_id != player_id) {
            continue;
        }

        const auto found = std::ranges::lower_bound(view.entries, line.ordinal,
                                                    std::ranges::less{},
                                                    &bot_view_entry::ordinal);

        if (found != view.entries.end() && found->ordinal == line.ordinal) {
            continue;
        }

        bot_view_entry copy;
        copy.ordinal = line.ordinal;
        copy.kind = line.kind;
        copy.speaker = line.speaker;

        // A heard line reads as one sentence naming its speaker, so the pane
        // needs no name label over the bubble.
        copy.text = line.kind == net::bot_entry_kind::Heard
                        ? engine::i18n::format(key::botsHeardLine, line.speaker,
                                               line.text)
                        : line.text;

        if (ready && view.newest_seen > 0 && line.ordinal > view.newest_seen) {
            view.appear.try_emplace(line.ordinal, 0.0F);
        }

        view.entries.insert(found, std::move(copy));

        if (view.entries.size() > bots_view_limit) {
            view.entries.erase(view.entries.begin());
        }
    }

    // The newest page answered, so the empty-pane latch no longer guards
    // anything.
    if (before == 0 && !view.entries.empty()) {
        view.newest_requested = false;
    }
}

/// Ages every line's appear animation one frame and drops the finished ones,
/// so the per-ordinal maps hold only the lines still animating in.
void advance_entry_ages(play_state &state, float dt) {
    for (auto &pair : state.bots_views) {
        bot_window_view &view = pair.second;

        for (auto age = view.appear.begin(); age != view.appear.end();) {
            age->second += dt;

            if (age->second >= bots_appear_seconds) {
                age = view.appear.erase(age);
            } else {
                ++age;
            }
        }
    }
}

void draw_bots_list(frame_state &frame, play_state &state,
                    net::session &session_data, const rect &list_box,
                    bool ready, float opacity) {
    draw_pane_face(frame, list_box, opacity);

    const rect inner = list_box.inset(bots_list_padding);

    const float stride = engine::ui::row_height + bots_row_gap;

    const float list_content =
        stride * static_cast<float>(session_data.bots.size());

    // The bar's band comes off the rows only while the list scrolls: a room
    // with a few bots keeps every dp of the name for its status label.
    const float row_width =
        engine::ui::widget_detail::scroll_content_width(inner, list_content);

    const widget_id list_scroll = widget_key("play-bots-list-scroll");

    const float offset =
        engine::ui::scroll_area(frame, list_scroll, inner, list_content);

    float y = inner.y - offset;

    for (std::size_t index = 0; index < session_data.bots.size(); ++index) {
        const net::bot_info &row = session_data.bots.at(index);

        const rect row_box{
            .x = inner.x,
            .y = y,
            .w = row_width,
            .h = engine::ui::row_height,
        };

        const widget_id row_id = widget_key("play-bots-row", index);

        if (draw_row_face(frame, row_id, row_box, ready,
                          row.player_id == state.bots_selected, opacity)) {
            state.bots_selected = row.player_id;
        }

        const std::string_view status = bot_status_label(row.status);

        text_style status_style = engine::ui::make_text_style(
            bots_status_size, theme::secondary.scaled_alpha(opacity),
            text_align::Right, engine::ui::row_height);

        status_style.ellipsis = true;

        const float status_width = frame.text->measure(status, status_style);

        text_style name_style = engine::ui::make_text_style(
            theme::body_size, theme::body_text.scaled_alpha(opacity),
            text_align::Left, engine::ui::row_height);

        name_style.ellipsis = true;

        const float text_left = row_box.x + bots_text_padding;
        const float text_width = row_box.w - (bots_text_padding * 2.0F);

        frame.text->draw(
            *frame.draw, row.character_name,
            {
                .x = text_left,
                .y = row_box.y,
                .w = std::max(1.0F, text_width - status_width - bots_row_gap),
                .h = row_box.h,
            },
            name_style);

        frame.text->draw(*frame.draw, status,
                         {
                             .x = text_left + text_width - status_width,
                             .y = row_box.y,
                             .w = status_width,
                             .h = row_box.h,
                         },
                         status_style);

        y += stride;
    }

    engine::ui::scroll_area_end(
        frame, list_scroll, inner,
        {.content_height = list_content, .offset = offset}, opacity);

    if (session_data.bots.empty()) {
        label(frame, inner, engine::i18n::tr(key::botsEmpty), theme::small_size,
              theme::secondary.scaled_alpha(opacity), text_align::Center);
    }
}

/// Drops the per-bot copies of bots that left the room and folds the log lines
/// of the ones still listed, so the pane never keeps a conversation of a bot
/// the list no longer shows.
void prune_bot_views(net::session &session_data, play_state &state,
                     bool ready) {
    for (auto view = state.bots_views.begin();
         view != state.bots_views.end();) {
        const bool present = std::ranges::any_of(
            session_data.bots, [id = view->first](const net::bot_info &row) {
                return row.player_id == id;
            });

        if (present) {
            merge_bot_lines(session_data, state, view->first, ready);
            ++view;
        } else {
            view = state.bots_views.erase(view);
        }
    }
}

/// Keeps the selection on a bot that still exists, falling back to the first
/// row, and returns it for the panes that draw it.
net::bot_info *select_bot(net::session &session_data, play_state &state) {
    if (std::ranges::none_of(session_data.bots, [id = state.bots_selected](
                                                    const net::bot_info &row) {
            return row.player_id == id;
        })) {
        state.bots_selected =
            session_data.bots.empty() ? 0 : session_data.bots.front().player_id;
    }

    const auto found = std::ranges::find_if(
        session_data.bots,
        [id = state.bots_selected](const net::bot_info &row) {
            return row.player_id == id;
        });

    if (found == session_data.bots.end()) {
        return nullptr;
    }

    return &*found;
}

/// An admin that missed the live pushes still sees the conversation: selecting
/// a bot with nothing loaded asks for the newest page once, and the pane then
/// knows whether it already holds the very first line.
void load_newest_page(play::driver *driver, play_state &state,
                      net::bot_info *bot) {
    if (bot == nullptr) {
        return;
    }

    bot_window_view &view = state.bots_views[state.bots_selected];

    if (view.entries.empty() && !view.newest_requested) {
        view.newest_requested = true;

        if (driver != nullptr) {
            driver->request_bot_history(
                {.player_id = state.bots_selected, .ordinal = bots_no_ordinal});
        }
    }

    bot->log_complete =
        !view.entries.empty() && view.entries.front().ordinal == 1;
}

/// The Add and Kick row under the list; Add opens a window that starts from a
/// clean answer, and Kick asks the room through the driver.
void draw_bots_buttons(core::state &game, frame_state &frame, play_state &state,
                       net::session &session_data, const rect &list_box,
                       float buttons_y, bool ready, float opacity,
                       net::bot_info *bot) {
    const std::string_view add_label = engine::i18n::tr(key::commonAdd);

    const rect add_box = button_box(
        frame, {.x = list_box.x, .y = buttons_y}, add_label,
        {.size = theme::body_size, .height = engine::ui::row_height});

    button_style add_style;
    add_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("play-bots-add"), add_box,
                           add_label, add_style) &&
        ready) {
        // A result that arrived while the add window was closed is stale; the
        // new attempt starts from a clean answer.
        session_data.bot_result_seen = false;

        session_data.bot_result = net::bot_add_reason::None;
        state.bots_denial = net::bot_add_reason::None;
        state.bots_add_pending = false;
        state.bots_add_open = true;
    }

    const std::string_view kick_label = engine::i18n::tr(key::botsKick);

    const rect kick_box = button_box(
        frame, {.x = add_box.right() + bots_row_gap, .y = buttons_y},
        kick_label,
        {.size = theme::body_size, .height = engine::ui::row_height});

    button_style kick_style;
    kick_style.alpha = opacity;
    kick_style.disabled = bot == nullptr;

    if (engine::ui::button(frame, widget_key("play-bots-kick"), kick_box,
                           kick_label, kick_style) &&
        ready && bot != nullptr) {
        core::active_play_driver(game)->submit_kick(bot->player_id);
    }
}

/// The Close button and the context statistics beside it, so the footer of both
/// the conversation and the role list reads the same way.
void draw_bots_footer(frame_state &frame, play_state &state,
                      const net::bot_info *bot, const rect &footer,
                      float opacity, bool ready) {
    const std::string_view close_label = engine::i18n::tr(key::commonClose);

    const rect close_box = button_box(
        frame, {.x = footer.x, .y = footer.y}, close_label,
        {.size = theme::body_size, .height = theme::modal_footer_height});

    button_style close_style;
    close_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("play-bots-close"), close_box,
                           close_label, close_style) &&
        ready) {
        state.bots_open = false;
    }

    if (bot == nullptr) {
        return;
    }

    const std::string &stats = bots_stats_caption::instance().text(
        bot->context_tokens, bot->cache_permille);

    text_style stats_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Right, theme::modal_footer_height);

    stats_style.ellipsis = true;

    frame.text->draw(
        *frame.draw, stats,
        {
            .x = close_box.right() + bots_pane_gap,
            .y = footer.y,
            .w = footer.right() - close_box.right() - bots_pane_gap,
            .h = footer.h,
        },
        stats_style);
}
} // namespace

/// Where the roster, its buttons and the conversation sit inside the window's
/// body: side by side while the body is wide enough for both columns to read,
/// stacked once it is not.
struct bots_body_boxes {
    rect list;
    float buttons_y = 0.0F;
    rect pane;
};

bots_body_boxes bots_boxes_for(const rect &body) {
    bots_body_boxes boxes;

    const float buttons_row = engine::ui::row_height;

    if (body.w >= bots_split_width) {
        boxes.list = {
            .x = body.x,
            .y = body.y,
            .w = bots_list_width,
            .h = body.bottom() - buttons_row - bots_list_actions_gap - body.y,
        };

        boxes.buttons_y = boxes.list.bottom() + bots_list_actions_gap;

        boxes.pane = {
            .x = boxes.list.right() + bots_pane_gap,
            .y = body.y,
            .w = body.right() - boxes.list.right() - bots_pane_gap,
            .h = body.h,
        };

        return boxes;
    }

    const float list_height =
        std::min(bots_stacked_list_height, body.h * 0.45F);

    boxes.list = {
        .x = body.x,
        .y = body.y,
        .w = body.w,
        .h = list_height,
    };

    boxes.buttons_y = boxes.list.bottom() + bots_list_actions_gap;

    const float pane_y = boxes.buttons_y + buttons_row + bots_pane_gap;

    boxes.pane = {
        .x = body.x,
        .y = pane_y,
        .w = body.w,
        .h = std::max(0.0F, body.bottom() - pane_y),
    };

    return boxes;
}

void draw_bots_window(core::state &game, frame_state &frame, play_state &state,
                      bool open) {
    const float opacity = state.bots.alpha();

    const bool ready = open && state.bots.revealed();

    // The add window draws above this one from the same popup pass, so it
    // covers the roster while it is on screen, even while it fades out;
    // leaving the rows live underneath lets a tap through its dim pick a
    // different bot.
    const bool covered = state.bots_add.visible();

    const engine::ui::modal_scope guard{frame, opacity, !ready || covered};

    const rect box =
        engine::ui::panel_box(frame, {
                                         .width = bots_window_width,
                                         .height = bots_window_height,
                                         .margin = play_modal_margin,
                                     });

    const rect area =
        dialog_panel(frame, box, engine::i18n::tr(key::botsTitle), opacity);

    if (game.session == nullptr) {
        return;
    }

    net::session &session_data = *game.session;

    play::driver *driver = core::active_play_driver(game);

    prune_bot_views(session_data, state, ready);

    advance_entry_ages(state, frame.dt);

    net::bot_info *bot = select_bot(session_data, state);

    load_newest_page(driver, state, bot);

    const float footer_y = area.y + area.h - theme::modal_footer_height;

    const rect footer{
        .x = area.x,
        .y = footer_y,
        .w = area.w,
        .h = theme::modal_footer_height,
    };

    // The body starts under the title divider, so neither the framed list nor
    // the conversation pane touches it; the footer keeps its own gap below.
    const float body_top = area.y + bots_window_top_gap;

    const rect body{
        .x = area.x,
        .y = body_top,
        .w = area.w,
        .h = footer.y - bots_footer_gap - body_top,
    };

    const bots_body_boxes boxes = bots_boxes_for(body);

    draw_bots_list(frame, state, session_data, boxes.list, ready, opacity);

    draw_bots_buttons(game, frame, state, session_data, boxes.list,
                      boxes.buttons_y, ready, opacity, bot);

    if (bot != nullptr) {
        draw_conversation(frame, *bot, state.bots_views[state.bots_selected],
                          boxes.pane, ready, opacity, driver);
    } else {
        draw_conversation_empty(frame, boxes.pane, opacity);
    }

    draw_bots_footer(frame, state, bot, footer, opacity, ready);
}
} // namespace manotete::game::ui
