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
#include "manotete/game/core/game.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/label_cache.h"
#include "manotete/game/ui/play_bots_layout.h"
#include "manotete/game/ui/play_bots_view.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame;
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

/// The context token count as the footer reads it: plain below a thousand,
/// one decimal of K above, and a whole number of K without the decimal, so
/// 999 stays "999" while 1189 reads "1.2K" and 200000 reads "200K".
/// @param tokens Count or index used by tokens.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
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
        std::uint64_t key =
            label_key_text(label_key_seed(), engine::i18n::locale::language());

        key = label_key_value(key, context_tokens);
        key = label_key_value(key, cache_permille);

        if (!cache.matches(key)) {
            const std::string permille_text =
                std::to_string(cache_permille / 10U);

            cache.store(key,
                        engine::i18n::format(key::botsStats,
                                             bots_token_text(context_tokens),
                                             permille_text));
        }

        return cache.text();
    }

    label_cache cache;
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
} // namespace

void play_view::draw_bots_list(frame &frame, net::session &session_data,
                               const rect &list_box, bool ready,
                               float opacity) {
    play_view &state = *this;
    play_shared_helpers::draw_pane_face(frame, list_box, opacity);

    const rect inner = list_box.inset(bots_list_padding);

    const float stride = engine::ui::row_height + bots_row_gap;

    const float list_content =
        stride * static_cast<float>(session_data.context().bots.size());

    // The bar's band comes off the rows only while the list scrolls: a room
    // with a few bots keeps every dp of the name for its status label.
    const float row_width =
        engine::ui::widget_detail::scroll_content_width(inner, list_content);

    const widget_id list_scroll = widget_key("play-bots-list-scroll");

    const float offset =
        frame.scrolling().scroll_area(list_scroll, inner, list_content);

    float y = inner.y - offset;

    for (std::size_t index = 0; index < session_data.context().bots.size();
         ++index) {
        const net::bot_info &row = session_data.context().bots.at(index);

        const rect row_box{
            .x = inner.x,
            .y = y,
            .w = row_width,
            .h = engine::ui::row_height,
        };

        const widget_id row_id = widget_key("play-bots-row", index);

        if (play_shared_helpers::draw_row_face(
                frame, row_id, row_box, ready,
                row.player_id == state.bots_selected(), opacity)) {
            state.bots_selected() = row.player_id;
        }

        const std::string_view status = bot_status_label(row.status);

        text_style status_style = engine::ui::make_text_style(
            bots_status_size, theme::secondary.scaled_alpha(opacity),
            text_align::Right, engine::ui::row_height);

        status_style.ellipsis = true;

        const float status_width =
            frame.surfaces().text().measure(status, status_style);

        text_style name_style = engine::ui::make_text_style(
            theme::body_size, theme::body_text.scaled_alpha(opacity),
            text_align::Left, engine::ui::row_height);

        name_style.ellipsis = true;

        const float text_left = row_box.x + bots_text_padding;
        const float text_width = row_box.w - (bots_text_padding * 2.0F);

        frame.surfaces().text().draw(
            frame.surfaces().draw(), row.character_name,
            {
                .x = text_left,
                .y = row_box.y,
                .w = std::max(1.0F, text_width - status_width - bots_row_gap),
                .h = row_box.h,
            },
            name_style);

        frame.surfaces().text().draw(
            frame.surfaces().draw(), status,
            {
                .x = text_left + text_width - status_width,
                .y = row_box.y,
                .w = status_width,
                .h = row_box.h,
            },
            status_style);

        y += stride;
    }

    frame.scrolling().scroll_area_end(
        list_scroll, inner, {.content_height = list_content, .offset = offset},
        opacity);

    if (session_data.context().bots.empty()) {
        screen_helpers::label(
            frame, inner, engine::i18n::tr(key::botsEmpty), theme::small_size,
            theme::secondary.scaled_alpha(opacity), text_align::Center);
    }
}

/// The Add and Kick row under the list; Add opens a window that starts from a
/// clean answer, and Kick asks the room through the driver.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param session_data Session state being initialized or restored.
/// @param list_box Bounding rectangle of the scrolling list.
/// @param buttons_y Scalar value in buttons y, in the units of the surrounding
/// layout.
/// @param ready True when the action is enabled and acknowledged.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @param bot Bot player state and its configured behaviour.
/// @throws std::bad_alloc when allocating state or buffers.
void play_view::draw_bots_buttons(core::game &game, frame &frame,
                                  net::session &session_data,
                                  const rect &list_box, float buttons_y,
                                  bool ready, float opacity,
                                  net::bot_info *bot) {
    play_view &state = *this;
    const std::string_view add_label = engine::i18n::tr(key::commonAdd);

    const rect add_box = button_box(
        frame, {.x = list_box.x, .y = buttons_y}, add_label,
        {.size = theme::body_size, .height = engine::ui::row_height});

    button_style add_style;
    add_style.alpha = opacity;

    if (frame.buttons().button(widget_key("play-bots-add"), add_box, add_label,
                               add_style) &&
        ready) {
        // A result that arrived while the add window was closed is stale; the
        // new attempt starts from a clean answer.
        session_data.context().bot_result_seen = false;

        session_data.context().bot_result = net::bot_add_reason::None;
        state.bots_denial() = net::bot_add_reason::None;
        state.bots_add_pending() = false;
        state.bots_add_open() = true;
    }

    const std::string_view kick_label = engine::i18n::tr(key::botsKick);

    const rect kick_box = button_box(
        frame, {.x = add_box.right() + bots_row_gap, .y = buttons_y},
        kick_label,
        {.size = theme::body_size, .height = engine::ui::row_height});

    button_style kick_style;
    kick_style.alpha = opacity;
    kick_style.disabled = bot == nullptr;

    if (frame.buttons().button(widget_key("play-bots-kick"), kick_box,
                               kick_label, kick_style) &&
        ready && bot != nullptr) {
        game.active_play_driver()->submit_kick(bot->player_id);
    }
}

/// The Close button and the context statistics beside it, so the footer of both
/// the conversation and the role list reads the same way.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param bot Bot player state and its configured behaviour.
/// @param footer Footer rectangle or button identifiers of the dialog.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @param ready True when the action is enabled and acknowledged.
/// @throws std::bad_alloc when allocating state or buffers.
void play_view::draw_bots_footer(frame &frame, const net::bot_info *bot,
                                 const rect &footer, float opacity,
                                 bool ready) {
    play_view &state = *this;
    const std::string_view close_label = engine::i18n::tr(key::commonClose);

    const rect close_box = button_box(
        frame, {.x = footer.x, .y = footer.y}, close_label,
        {.size = theme::body_size, .height = theme::modal_footer_height});

    button_style close_style;
    close_style.alpha = opacity;

    if (frame.buttons().button(widget_key("play-bots-close"), close_box,
                               close_label, close_style) &&
        ready) {
        state.bots_open() = false;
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

    frame.surfaces().text().draw(
        frame.surfaces().draw(), stats,
        {
            .x = close_box.right() + bots_pane_gap,
            .y = footer.y,
            .w = footer.right() - close_box.right() - bots_pane_gap,
            .h = footer.h,
        },
        stats_style);
}

/// Where the roster, its buttons and the conversation sit inside the window's
/// body: side by side while the body is wide enough for both columns to read,
/// stacked once it is not.
/// @param body Inner body rectangle in logical pixels.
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

void play_view::draw_bots_window(core::game &game, frame &frame, bool open) {
    play_view &state = *this;
    const float opacity = state.bots().alpha();

    const bool ready = open && state.bots().revealed();

    // The add window draws above this one from the same popup pass, so it
    // covers the roster while it is on screen, even while it fades out;
    // leaving the rows live underneath lets a tap through its dim pick a
    // different bot.
    const bool covered = state.bots_add().visible();

    const dialog_window shell{frame,
                              {
                                  .width = bots_window_width,
                                  .height = bots_window_height,
                                  .margin = play_modal_margin,
                              },
                              engine::i18n::tr(key::botsTitle),
                              opacity,
                              ready && !covered};

    const rect area = shell.content();

    if (game.session() == nullptr) {
        return;
    }

    net::session &session_data = *game.session();

    play::driver *active = game.active_play_driver();

    play::room_driver *driver =
        active != nullptr ? active->as_room_driver() : nullptr;

    state.bots_view().prune_bot_views(session_data, ready);

    state.bots_view().advance_entry_ages(frame.metrics().dt());

    net::bot_info *bot = state.bots_view().select_bot(session_data);

    state.bots_view().load_newest_page(driver, bot);

    const rect footer = shell.footer_box();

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

    state.draw_bots_list(frame, session_data, boxes.list, ready, opacity);

    state.draw_bots_buttons(game, frame, session_data, boxes.list,
                            boxes.buttons_y, ready, opacity, bot);

    if (bot != nullptr) {
        play_shared_helpers::draw_conversation(
            frame, *bot, state.bots_views()[state.bots_selected()], boxes.pane,
            ready, opacity, driver);
    } else {
        play_shared_helpers::draw_conversation_empty(frame, boxes.pane,
                                                     opacity);
    }

    state.draw_bots_footer(frame, bot, footer, opacity, ready);
}
} // namespace manotete::game::ui
