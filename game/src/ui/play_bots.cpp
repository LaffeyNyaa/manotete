#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"
#include "mano/game/core/state.h"
#include "mano/game/net/lobby.h"
#include "mano/game/net/roles.h"
#include "mano/game/net/session.h"
#include "mano/game/play/room.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/play_shared.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {
namespace {

using engine::ui::button_style;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

constexpr float bots_window_width = 720.0f;
constexpr float bots_window_height = 520.0f;

constexpr float bots_add_window_width = 520.0f;

/** The add window grew past the unframed list's height so the framed role list
    keeps the old visible row count once the top gap and the frame's padding
    moved in. */
constexpr float bots_add_window_height = 456.0f;

constexpr float bots_list_width = 236.0f;
constexpr float bots_pane_gap = 16.0f;
constexpr float bots_row_gap = 4.0f;
constexpr float bots_footer_gap = 16.0f;
constexpr float bots_dot_size = 12.0f;
constexpr int bots_status_size = 14;

/** The gap under the title bar's accent line before the window body starts, so
    neither the list frame nor the conversation pane touches that line. */
constexpr float bots_window_top_gap = 14.0f;

/** The gap between the list frame and the row of Add and Kick buttons under
    it, so the buttons read as their own row instead of hugging the frame. */
constexpr float bots_list_actions_gap = 12.0f;

/** The gap between the framed role list and the denial line below it in the
    add window. */
constexpr float bots_list_denial_gap = 12.0f;

/** The width a scrolling list keeps clear of its rows for the engine's scroll
    bar, so neither a row nor its status text ever sits under the thumb. */
constexpr float bots_scrollbar_width = 10.0f;

/** The list frame's inner padding on every side, taken from the conversation
    pane's content inset so both columns start their lines on the same top edge
    and a row never touches the frame; the last row still clears the pane
    bottom when the list scrolls to its end. */
constexpr float bots_list_padding = bots_text_padding;

/** The per-bot conversation copy stops growing here, the way the session log
    does; older lines drop and the "view more" control can fetch them again. */
constexpr std::size_t bots_view_limit = 2000;

/** The context token count as the footer reads it: plain below a thousand,
    one decimal of K above, and a whole number of K without the decimal, so
    999 stays "999" while 1189 reads "1.2K" and 200000 reads "200K". */
std::string bots_token_text(std::uint32_t tokens) {
    if (tokens < 1000u) {
        return std::to_string(tokens);
    }

    /** Tenths of a K, rounded half up in integers, so the readout never
        depends on the floating-point formatting locale. */
    const std::uint32_t tenths = (tokens + 50u) / 100u;

    std::string text = std::to_string(tenths / 10u);

    if (tenths % 10u != 0u) {
        text += '.';
        text += static_cast<char>('0' + tenths % 10u);
    }

    text += 'K';

    return text;
}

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

std::string_view bot_denial_label(net::bot_add_reason reason) {
    switch (reason) {
    case net::bot_add_reason::NotEnabled:
        return engine::i18n::tr(key::botsDeniedNotEnabled);
    case net::bot_add_reason::NoConfig:
        return engine::i18n::tr(key::botsDeniedNoConfig);
    case net::bot_add_reason::Capacity:
        return engine::i18n::tr(key::botsDeniedCapacity);
    case net::bot_add_reason::CharacterUnavailable:
        return engine::i18n::tr(key::botsDeniedUnavailable);
    case net::bot_add_reason::NotAdmin:
        return engine::i18n::tr(key::botsDeniedNotAdmin);
    default:
        return {};
    }
}

/** Merges the session log lines of one bot into the window's ordered copy, so
    the pane keeps lines the shared log may later prune and never shows a line
    twice. A line that arrives live, while the window watches this pane and
    has already shown its newest, starts its appear animation here. */
void merge_bot_lines(net::session &session_data, play_state &state,
                     std::uint32_t player_id, bool ready) {
    bot_window_view &view = state.bots_views[player_id];

    const std::size_t before = view.entries.size();

    for (const net::bot_log_entry &line : session_data.bot_log) {
        if (line.player_id != player_id) {
            continue;
        }

        const auto found = std::lower_bound(
            view.entries.begin(), view.entries.end(), line.ordinal,
            [](const bot_view_entry &entry, std::uint32_t ordinal) {
                return entry.ordinal < ordinal;
            });

        if (found != view.entries.end() && found->ordinal == line.ordinal) {
            continue;
        }

        bot_view_entry copy;
        copy.ordinal = line.ordinal;
        copy.kind = line.kind;
        copy.speaker = line.speaker;

        /** A heard line reads as one sentence naming its speaker, so the pane
            needs no name label over the bubble. */
        copy.text =
            line.kind == net::bot_entry_kind::Heard
                ? engine::i18n::format(key::botsHeardLine, line.speaker.c_str(),
                                       line.text.c_str())
                : line.text;

        if (ready && view.newest_seen > 0 && line.ordinal > view.newest_seen) {
            view.appear.try_emplace(line.ordinal, 0.0f);
        }

        view.entries.insert(found, std::move(copy));

        if (view.entries.size() > bots_view_limit) {
            view.entries.erase(view.entries.begin());
        }
    }

    /** The newest page answered, so the empty-pane latch no longer guards
        anything. */
    if (before == 0 && !view.entries.empty()) {
        view.newest_requested = false;
    }
}

/** Ages every line's appear animation one frame and drops the finished ones,
    so the per-ordinal maps hold only the lines still animating in. */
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

/** Draws one selectable row with its face interpolating on hover and press,
    the way every list row in the game does, and reports the click. */
bool draw_row_face(frame_state &frame, const widget_id &id, const rect &box,
                   bool enabled, bool selected, float opacity) {
    engine::ui::widget_state &widget = frame.state(id);

    const bool pressed = engine::ui::pressable(frame, id, box, widget, enabled);

    engine::ui::color face =
        selected ? theme::control_hover
                 : engine::ui::mix(theme::control, theme::control_hover,
                                   widget.hover);

    face = engine::ui::mix(face, theme::control_press, widget.press);

    const corners radius{theme::control_radius};

    frame.draw->fill_rounded(box, face.scaled_alpha(opacity), radius);

    frame.draw->stroke(
        box,
        (selected ? theme::accent
                  : engine::ui::mix(theme::border, theme::border_hover,
                                    widget.hover))
            .scaled_alpha(opacity),
        radius, theme::stroke);

    return pressed;
}

void draw_bots_list(frame_state &frame, play_state &state,
                    net::session &session_data, const rect &list_box,
                    bool ready, float opacity) {
    draw_pane_face(frame, list_box, opacity);

    const rect inner = list_box.inset(bots_list_padding);

    const float stride = engine::ui::row_height + bots_row_gap;

    const float list_content =
        stride * static_cast<float>(session_data.bots.size());

    const float row_width = inner.w - bots_scrollbar_width;

    const widget_id list_scroll = widget_key("play-bots-list-scroll");

    const float offset =
        engine::ui::scroll_area(frame, list_scroll, inner, list_content);

    float y = inner.y - offset;

    for (std::size_t index = 0; index < session_data.bots.size(); ++index) {
        const net::bot_info &row = session_data.bots[index];

        const rect row_box{inner.x, y, row_width, engine::ui::row_height};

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
        const float text_width = row_box.w - bots_text_padding * 2.0f;

        frame.text->draw(
            *frame.draw, row.character_name,

            {text_left, row_box.y,
             std::max(1.0f, text_width - status_width - bots_row_gap),
             row_box.h},

            name_style);

        frame.text->draw(*frame.draw, status,

                         {text_left + text_width - status_width, row_box.y,
                          status_width, row_box.h},

                         status_style);

        y += stride;
    }

    engine::ui::scroll_area_end(frame, list_scroll, inner, list_content, offset,
                                opacity);

    if (session_data.bots.empty()) {
        label(frame, inner, engine::i18n::tr(key::botsEmpty), theme::small_size,
              theme::secondary.scaled_alpha(opacity), text_align::Center);
    }
}

} // namespace

void draw_bots_window(core::state &game, frame_state &frame, play_state &state,
                      bool open) {
    const float opacity = std::clamp(state.bots.current, 0.0f, 1.0f);

    const bool ready =
        open && state.bots.current >= 1.0f && state.bots.target >= 1.0f;

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    engine::ui::modal_backdrop(frame, opacity);

    const rect box{
        (static_cast<float>(frame.dp_width) - bots_window_width) * 0.5f,
        (static_cast<float>(frame.dp_height) - bots_window_height) * 0.5f,
        bots_window_width, bots_window_height};

    const rect area =
        dialog_panel(frame, box, engine::i18n::tr(key::botsTitle), opacity);

    if (game.session == nullptr) {
        return;
    }

    net::session &session_data = *game.session;

    play::driver *driver = core::active_play_driver(game);

    for (auto view = state.bots_views.begin();
         view != state.bots_views.end();) {
        const bool present =
            std::any_of(session_data.bots.begin(), session_data.bots.end(),
                        [id = view->first](const net::bot_info &row) {
                            return row.player_id == id;
                        });

        if (present) {
            merge_bot_lines(session_data, state, view->first, ready);
            ++view;
        } else {
            view = state.bots_views.erase(view);
        }
    }

    advance_entry_ages(state, frame.dt);

    if (std::none_of(session_data.bots.begin(), session_data.bots.end(),
                     [id = state.bots_selected](const net::bot_info &row) {
                         return row.player_id == id;
                     })) {
        state.bots_selected =
            session_data.bots.empty() ? 0 : session_data.bots.front().player_id;
    }

    net::bot_info *bot = nullptr;

    for (net::bot_info &row : session_data.bots) {
        if (row.player_id == state.bots_selected) {
            bot = &row;
            break;
        }
    }

    if (bot != nullptr) {
        bot_window_view &view = state.bots_views[state.bots_selected];

        /** An admin that missed the live pushes still sees the conversation:
            selecting a bot with nothing loaded asks for the newest page once.
         */
        if (view.entries.empty() && !view.newest_requested) {
            view.newest_requested = true;

            if (driver != nullptr) {
                driver->request_bot_history(state.bots_selected,
                                            bots_no_ordinal);
            }
        }

        bot->log_complete =
            !view.entries.empty() && view.entries.front().ordinal == 1;
    }

    const float footer_y = area.y + area.h - theme::modal_footer_height;

    const rect footer{area.x, footer_y, area.w, theme::modal_footer_height};

    /** The body starts under the accent line, so neither the framed list nor
        the conversation pane touches it; the footer keeps its own gap below. */
    const float body_top = area.y + bots_window_top_gap;

    const rect body{area.x, body_top, area.w,
                    footer.y - bots_footer_gap - body_top};

    const float buttons_y = body.bottom() - engine::ui::row_height;

    const rect list_box{body.x, body.y, bots_list_width,
                        buttons_y - bots_list_actions_gap - body.y};

    draw_bots_list(frame, state, session_data, list_box, ready, opacity);

    const std::string_view add_label = engine::i18n::tr(key::commonAdd);

    const rect add_box = button_box(frame, {list_box.x, buttons_y}, add_label,
                                    theme::body_size, engine::ui::row_height);

    button_style add_style;
    add_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("play-bots-add"), add_box,
                           add_label, add_style) &&
        ready) {
        /** A result that arrived while the add window was closed is stale; the
            new attempt starts from a clean answer. */
        session_data.bot_result_seen = false;

        session_data.bot_result = net::bot_add_reason::None;
        state.bots_denial = net::bot_add_reason::None;
        state.bots_add_pending = false;
        state.bots_add_open = true;
    }

    const std::string_view kick_label = engine::i18n::tr(key::botsKick);

    const rect kick_box =
        button_box(frame, {add_box.right() + bots_row_gap, buttons_y},

                   kick_label, theme::body_size, engine::ui::row_height);

    button_style kick_style;
    kick_style.alpha = opacity;
    kick_style.disabled = bot == nullptr;

    if (engine::ui::button(frame, widget_key("play-bots-kick"), kick_box,
                           kick_label, kick_style) &&
        ready && bot != nullptr) {
        core::active_play_driver(game)->submit_kick(bot->player_id);
    }

    const rect pane{list_box.right() + bots_pane_gap, body.y,
                    body.right() - list_box.right() - bots_pane_gap, body.h};

    if (bot != nullptr) {
        draw_conversation(frame, *bot, state.bots_views[state.bots_selected],
                          pane, ready, opacity, driver);
    } else {
        draw_conversation_empty(frame, pane, opacity);
    }

    const std::string_view close_label = engine::i18n::tr(key::commonClose);

    const rect close_box =
        button_box(frame, {footer.x, footer.y}, close_label, theme::body_size,

                   theme::modal_footer_height);

    button_style close_style;
    close_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("play-bots-close"), close_box,
                           close_label, close_style) &&
        ready) {
        state.bots_open = false;
    }

    if (bot != nullptr) {
        const std::string context_text = bots_token_text(bot->context_tokens);

        const std::string percent_text =
            std::to_string(bot->cache_permille / 10u);

        const std::string stats = engine::i18n::format(
            key::botsStats, context_text.c_str(), percent_text.c_str());

        text_style stats_style = engine::ui::make_text_style(
            theme::small_size, theme::secondary.scaled_alpha(opacity),
            text_align::Right, theme::modal_footer_height);

        stats_style.ellipsis = true;

        frame.text->draw(*frame.draw, stats,

                         {close_box.right() + bots_pane_gap, footer.y,
                          footer.right() - close_box.right() - bots_pane_gap,
                          footer.h},

                         stats_style);
    }
}

void draw_bots_add_window(core::state &game, frame_state &frame,
                          play_state &state, bool open) {
    const float opacity = std::clamp(state.bots_add.current, 0.0f, 1.0f);

    const bool ready =
        open && state.bots_add.current >= 1.0f && state.bots_add.target >= 1.0f;

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    engine::ui::modal_backdrop(frame, opacity);

    const rect box{
        (static_cast<float>(frame.dp_width) - bots_add_window_width) * 0.5f,
        (static_cast<float>(frame.dp_height) - bots_add_window_height) * 0.5f,
        bots_add_window_width, bots_add_window_height};

    const rect area =
        dialog_panel(frame, box, engine::i18n::tr(key::botsAddTitle), opacity);

    if (game.session == nullptr) {
        return;
    }

    net::session &session_data = *game.session;

    play::driver *driver = core::active_play_driver(game);

    /** The room's answer to the last add arrives here: an acceptance closes
        the window, a refusal shows its reason until the next attempt. */
    if (session_data.bot_result_seen) {
        session_data.bot_result_seen = false;

        if (session_data.bot_result == net::bot_add_reason::None) {
            state.bots_denial = net::bot_add_reason::None;
            state.bots_add_pending = false;
            state.bots_add_open = false;
        } else {
            state.bots_denial = session_data.bot_result;
            state.bots_add_pending = false;
        }
    }

    const std::vector<net::playable_role> roles = net::playable_roles(game);

    const float footer_y = area.y + area.h - theme::modal_footer_height;

    const rect footer{area.x, footer_y, area.w, theme::modal_footer_height};

    /** The body starts under the accent line, so the framed role list never
        touches it, and ends one footer gap above the Close button. */
    const float body_top = area.y + bots_window_top_gap;

    const rect body{area.x, body_top, area.w,
                    footer.y - bots_footer_gap - body_top};

    const std::string_view denial = bot_denial_label(state.bots_denial);

    text_style denial_style;

    float denial_height = 0.0f;

    if (!denial.empty()) {
        denial_style = engine::ui::make_text_style(
            theme::small_size, theme::secondary.scaled_alpha(opacity),
            text_align::Left, 0.0f);

        denial_style.wrap = true;

        denial_height =
            frame.text->measure_height(denial, denial_style, body.w);
    }

    const float denial_block =
        denial.empty() ? 0.0f : denial_height + bots_list_denial_gap;

    const rect list_box{body.x, body.y, body.w, body.h - denial_block};

    draw_pane_face(frame, list_box, opacity);

    const rect inner = list_box.inset(bots_list_padding);

    const float stride = engine::ui::row_height + bots_row_gap;
    const float list_content = stride * static_cast<float>(roles.size());

    const float row_width = inner.w - bots_scrollbar_width;

    const widget_id list_scroll = widget_key("play-bots-add-scroll");

    const float offset =
        engine::ui::scroll_area(frame, list_scroll, inner, list_content);

    float y = inner.y - offset;

    for (std::size_t index = 0; index < roles.size(); ++index) {
        const net::playable_role &role = roles[index];

        const rect row_box{inner.x, y, row_width, engine::ui::row_height};

        const widget_id row_id = widget_key("play-bots-add-row", index);

        const bool choosable = ready && driver != nullptr &&
                               !state.bots_add_pending &&
                               !(role.unique && role.taken);

        if (draw_row_face(frame, row_id, row_box, choosable, false, opacity)) {
            state.bots_denial = net::bot_add_reason::None;
            state.bots_add_pending = true;

            driver->submit_bot_add(role);
        }

        const rect dot{row_box.x + bots_text_padding,
                       row_box.y +
                           (engine::ui::row_height - bots_dot_size) * 0.5f,
                       bots_dot_size, bots_dot_size};

        frame.draw->fill_rounded(
            dot,
            engine::ui::color{role.color[0], role.color[1], role.color[2], 255}

                .scaled_alpha(opacity),
            corners{theme::control_radius});

        text_style name_style = engine::ui::make_text_style(
            theme::body_size,
            (choosable ? theme::body_text : theme::secondary)
                .scaled_alpha(opacity),
            text_align::Left, engine::ui::row_height);

        name_style.ellipsis = true;

        const float text_left = dot.right() + bots_pane_gap;

        const float text_width =
            row_box.right() - bots_text_padding - text_left;

        frame.text->draw(*frame.draw, role.name,
                         {text_left, row_box.y, text_width, row_box.h},

                         name_style);

        y += stride;
    }

    engine::ui::scroll_area_end(frame, list_scroll, inner, list_content, offset,
                                opacity);

    if (!denial.empty()) {
        frame.text->draw(*frame.draw, denial,

                         {body.x, list_box.bottom() + bots_list_denial_gap,
                          body.w, denial_height},

                         denial_style);
    }

    const std::string_view close_label = engine::i18n::tr(key::commonClose);

    const rect close_box =
        button_box(frame, {footer.x, footer.y}, close_label, theme::body_size,

                   theme::modal_footer_height);

    button_style close_style;
    close_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("play-bots-add-close"), close_box,
                           close_label, close_style) &&
        ready) {
        state.bots_add_open = false;
    }
}

} // namespace mano::game::ui
