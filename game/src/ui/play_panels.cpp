#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {

namespace {

using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float overlay_body_gap = 12.0f;

constexpr float history_name_height = 28.0f;
constexpr int history_text_size = 20;
constexpr float history_text_line = 26.0f;
constexpr float history_entry_gap = 14.0f;
constexpr float history_utterance_gap = 10.0f;
constexpr float empty_line_height = 28.0f;

constexpr int history_voice_button_size = 14;
constexpr float history_voice_button_height = 26.0f;
constexpr float history_voice_column_gap = 12.0f;

/** The engine draws its scroll bar inside the region it scrolls, so the text
    and the voice column stop short of that gutter. */
constexpr float history_scroll_gutter = 10.0f;

constexpr float character_column_width = 160.0f;
constexpr float character_column_margin = 12.0f;
constexpr float character_row_margin = 16.0f;
constexpr float character_card_width = 162.0f;
constexpr float character_card_height = 242.0f;
constexpr float character_fit_width = 158.0f;
constexpr float character_fit_height = 238.0f;
constexpr float character_bar_height = 28.0f;
constexpr float character_nickname_height = 24.0f;

void draw_dim(frame_state &frame, float opacity) {
    if (opacity <= 0.0f) {
        return;
    }

    frame.draw->fill(frame.viewport, play_overlay_dim.scaled_alpha(opacity));
}

/** The body of one play panel; every panel receives the view it draws from. */
using panel_body = void (*)(core::state &, frame_state &, play_state &, float);

void draw_panel(core::state &game, frame_state &frame, play_state &state,
                float opacity, bool &open, std::string_view title,
                panel_body body) {
    std::optional<input_block> guard;

    if (!open) {
        guard.emplace(frame);
    }

    draw_dim(frame, opacity);

    if (page_header(frame, title, true, opacity)) {
        open = false;

        if (!guard) {
            guard.emplace(frame);
        }
    }

    body(game, frame, state, opacity);
}

void draw_empty(frame_state &frame, const rect &body, std::string_view text,
                float &y, float opacity) {
    label(frame, {body.x, y, body.w, empty_line_height}, text,

          static_cast<int>(engine::ui::theme::small_size),
          engine::ui::theme::secondary.scaled_alpha(opacity), text_align::Left);

    y += empty_line_height;
}

/** Folds every field a history line's measured blocks depend on, so a line
    rewritten in place is re-measured while its untouched neighbours are not. */
std::uint64_t history_source_hash(const play::history_line &entry) {
    std::uint64_t hash = engine::core::fnv1a(entry.text);

    hash = engine::core::fnv1a(entry.name.empty() ? "" : "named", hash);
    hash = engine::core::fnv1a(entry.voiced ? "voiced" : "plain", hash);

    hash = engine::core::fnv1a(entry.preset_voiced ? "preset" : "synthesized",
                               hash);

    hash = engine::core::fnv1a(entry.bot ? "bot" : "person", hash);

    for (const std::string &piece : entry.utterance_texts) {
        hash = engine::core::fnv1a(piece, hash);
    }

    if (!entry.utterances.empty()) {
        hash = engine::core::fnv1a_bytes(
            entry.utterances.data(),
            entry.utterances.size() * sizeof(std::uint32_t), hash);
    }

    return hash;
}

void draw_history(core::state &game, frame_state &frame, play_state &state,
                  float opacity) {
    const play::room &room = *core::active_play_room(game);
    const rect body = overlay_body(frame);
    play::driver *driver = core::active_play_driver(game);

    if (state.history_voice_utterance != 0 &&
        (driver == nullptr || !state.history_open ||
         !driver->history_voice_playing())) {
        if (driver != nullptr) {
            driver->stop_history_voice();
        }

        state.history_voice_utterance = 0;
    }

    if (room.history.empty()) {
        float y = body.y;

        draw_empty(frame, body,
                   engine::i18n::tr(engine::i18n::key::playNoHistory), y,
                   opacity);

        return;
    }

    text_style body_style = engine::ui::make_text_style(
        history_text_size, engine::ui::theme::body_text.scaled_alpha(opacity),
        text_align::Left, history_text_line);

    body_style.wrap = true;

    text_style distant_style = body_style;
    distant_style.tint = engine::ui::theme::secondary.scaled_alpha(opacity);

    const std::string_view text_notice =
        engine::i18n::tr(engine::i18n::key::playHistoryAiTextNotice);

    const std::string_view voice_notice =
        engine::i18n::tr(engine::i18n::key::playHistoryAiVoiceNotice);

    const std::string_view text_voice_notice =
        engine::i18n::tr(engine::i18n::key::playHistoryAiTextVoiceNotice);

    const std::string_view play_label =
        engine::i18n::tr(engine::i18n::key::playHistoryPlay);

    const std::string_view stop_label =
        engine::i18n::tr(engine::i18n::key::playHistoryStop);

    const float play_width =
        button_width(frame, play_label, history_voice_button_size);

    const float stop_width =
        button_width(frame, stop_label, history_voice_button_size);

    const float column_width = std::max(play_width, stop_width);

    const float text_width =
        std::max(1.0f, body.w - history_scroll_gutter - column_width -
                           history_voice_column_gap);

    /** The measured list survives between frames: the room's history revision
        says whether any line changed, its source hash decides which one, and a
        language, width or scale change re-measures the whole list because it
        moves the wrap and the localized annotations. */
    history_layout_view &layout = state.history_layout;

    const std::string_view language = engine::i18n::language();

    if (layout.width != text_width || layout.scale != frame.scale ||
        std::string_view(layout.language) != language) {
        layout.entries.clear();
        layout.width = text_width;
        layout.scale = frame.scale;
        layout.language = std::string(language);
    }

    if (layout.revision != room.history_revision ||
        layout.entries.size() != room.history.size()) {
        if (!layout.entries.empty() &&
            layout.entries.front().id != room.history.front().id) {
            std::size_t kept = layout.entries.size();

            for (std::size_t index = 0; index < layout.entries.size();
                 ++index) {
                if (layout.entries[index].id == room.history.front().id) {
                    kept = index;
                    break;
                }
            }

            layout.entries.erase(layout.entries.begin(),
                                 layout.entries.begin() +
                                     static_cast<std::ptrdiff_t>(kept));
        }

        if (layout.entries.size() > room.history.size()) {
            layout.entries.resize(room.history.size());
        }

        for (std::size_t index = 0; index < layout.entries.size(); ++index) {
            if (layout.entries[index].id != room.history[index].id ||
                layout.entries[index].source_hash !=
                    history_source_hash(room.history[index])) {
                layout.entries.resize(index);
                break;
            }
        }

        for (std::size_t index = layout.entries.size();
             index < room.history.size(); ++index) {
            const play::history_line &entry = room.history[index];

            history_layout_entry measured;
            measured.id = entry.id;
            measured.source_hash = history_source_hash(entry);

            /** A broadcast line has no speaker, so it takes only its text's
                height; an empty name would leave a blank band above it. */
            const float name_height =
                entry.name.empty() ? 0.0f : history_name_height;

            const bool per_utterance =
                entry.voiced &&
                entry.utterance_texts.size() == entry.utterances.size() &&
                !entry.utterance_texts.empty();

            if (per_utterance) {
                measured.blocks.reserve(entry.utterance_texts.size());

                for (std::size_t piece = 0;
                     piece < entry.utterance_texts.size(); ++piece) {
                    history_block block;

                    block.text = entry.utterance_texts[piece];
                    block.utterance = entry.utterances[piece];

                    measured.blocks.push_back(std::move(block));
                }
            } else {
                history_block block;

                block.text = entry.text;

                measured.blocks.push_back(std::move(block));
            }

            if (entry.voiced) {
                if (!entry.preset_voiced) {
                    measured.blocks.back().text.append(
                        entry.bot ? text_voice_notice : voice_notice);
                }
            } else if (entry.bot) {
                measured.blocks.back().text.append(text_notice);
            }

            float text_height = 0.0f;

            for (std::size_t piece_index = 0;
                 piece_index < measured.blocks.size(); ++piece_index) {
                history_block &block = measured.blocks[piece_index];

                block.height = frame.text->measure_height(
                    block.text, body_style, text_width);

                block.offset = text_height;
                text_height += block.height;

                if (piece_index + 1 < measured.blocks.size()) {
                    text_height += history_utterance_gap;
                }
            }

            measured.entry_height =
                name_height + text_height + history_entry_gap;

            layout.entries.push_back(std::move(measured));
        }

        layout.revision = room.history_revision;
    }

    float content_height = 0.0f;

    for (const history_layout_entry &measured : layout.entries) {
        content_height += measured.entry_height;
    }

    const auto voice_button = [&](widget_id id, const rect &box,
                                  std::string_view label, bool enabled) {
        engine::ui::button_style style;

        style.font_size = history_voice_button_size;
        style.disabled = !enabled;
        style.alpha = opacity;

        const bool saved_interactive = frame.interactive;

        frame.interactive = saved_interactive && body.contains(frame.mouse);

        const bool pressed = engine::ui::button(frame, id, box, label, style);

        frame.interactive = saved_interactive;

        return pressed;
    };

    const widget_id scroll_id = widget_key("play-history-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, body, content_height);

    float y = body.y - offset;

    for (std::size_t index = 0; index < room.history.size(); ++index) {
        const play::history_line &entry = room.history[index];

        const history_layout_entry &measured = layout.entries[index];
        const float entry_height = measured.entry_height;

        const float name_height =
            entry.name.empty() ? 0.0f : history_name_height;

        const std::vector<history_block> &record = measured.blocks;

        if (y + entry_height >= body.y && y <= body.bottom()) {
            const engine::ui::color name_tint =
                entry.distant
                    ? engine::ui::theme::secondary.scaled_alpha(opacity)

                    : engine::ui::color{entry.color[0], entry.color[1],
                                        entry.color[2], 255}

                          .scaled_alpha(opacity);

            text_style name_style = engine::ui::make_text_style(
                22, name_tint, text_align::Left, history_name_height);

            name_style.face = engine::ui::font_face::Title;
            name_style.ellipsis = true;

            frame.text->draw(*frame.draw, entry.name,
                             {body.x, y, text_width, history_name_height},

                             name_style);

            const float record_top = y + name_height;

            for (const history_block &block : record) {
                const float piece_y = record_top + block.offset;

                frame.text->draw(*frame.draw, block.text,
                                 {body.x, piece_y, text_width, block.height},

                                 entry.distant ? distant_style : body_style);

                if (block.utterance != 0 && driver != nullptr) {
                    const bool playing =
                        state.history_voice_utterance == block.utterance;

                    const bool enabled =
                        driver->history_voice_available(block.utterance);

                    const std::string_view label =
                        playing ? stop_label : play_label;

                    const float label_width =
                        button_width(frame, label, history_voice_button_size);

                    const float x = body.x + text_width +
                                    history_voice_column_gap +
                                    (column_width - label_width);

                    const float button_height =
                        std::min(history_voice_button_height, block.height);

                    const rect box{x,
                                   piece_y + std::max(0.0f, (block.height -
                                                             button_height) *
                                                                0.5f),
                                   label_width, button_height};

                    const widget_id id =
                        widget_key("play-history-voice", block.utterance);

                    if (voice_button(id, box, label, enabled)) {
                        if (playing) {
                            driver->stop_history_voice();
                            state.history_voice_utterance = 0;
                        } else if (enabled) {
                            driver->play_history_voice(block.utterance);
                            state.history_voice_utterance = block.utterance;
                        }
                    }
                }
            }

            /** A restored line carries the voiced flag but no utterance ids,
                so its control stays visible and disabled instead of claiming
                the voice is still here. */
            if (entry.voiced && driver != nullptr && record.size() == 1 &&
                record.front().utterance == 0) {
                const float record_height = entry_height - history_entry_gap;

                const float button_height =
                    std::min(history_voice_button_height, record_height);

                const float x = body.x + text_width + history_voice_column_gap +
                                (column_width - play_width);

                const rect box{
                    x,
                    y + std::max(0.0f, (record_height - button_height) * 0.5f),
                    play_width, button_height};

                voice_button(
                    widget_key("play-history-voice-unavailable", entry.id), box,
                    play_label, false);
            }
        }

        y += entry_height;
    }

    engine::ui::scroll_area_end(frame, scroll_id, body, content_height, offset,
                                opacity);
}

/** Draws the character card image of a player, asking the GPU for its size only
    when the card texture changed. */
void draw_portrait(core::state &game, frame_state &frame, play_state &state,
                   const play::player &player, const rect &content,
                   float opacity) {
    stage_image &image = state.portraits[player.info.id];
    const std::string &path = play::expression_path(player, 0);

    if (path.empty()) {
        image = {};
        return;
    }

    const engine::gpu::texture_id texture = game.assets->texture(path);

    if (texture == engine::gpu::texture_none) {
        image = {};
        return;
    }

    if (image.texture != texture) {
        const std::pair<int, int> size = game.gpu->texture_size(texture);

        image = {texture, static_cast<float>(size.first),
                 static_cast<float>(size.second)};
    }

    if (image.width <= 0.0f || image.height <= 0.0f) {
        return;
    }

    const float scale = std::min(character_fit_width / image.width,
                                 character_fit_height / image.height);

    const float width = std::max(1.0f, std::floor(image.width * scale));
    const float height = std::max(1.0f, std::floor(image.height * scale));

    const rect image_box{content.x + std::round((content.w - width) * 0.5f),
                         content.y + std::round((content.h - height) * 0.5f),
                         width, height};

    engine::ui::image_style picture;
    picture.tint = engine::ui::color{255, 255, 255, 255}.scaled_alpha(opacity);

    frame.draw->image(image.texture, image_box, picture, 0.0f);
}

void draw_characters(core::state &game, frame_state &frame, play_state &state,
                     float opacity) {
    const play::room &room = *core::active_play_room(game);
    const rect body = overlay_body(frame);
    std::uint32_t count = 0;

    for (const play::player &player : room.players) {
        if (play_present_character(room, player)) {
            ++count;
        }
    }

    if (count == 0) {
        float y = body.y;

        draw_empty(frame, body,
                   engine::i18n::tr(engine::i18n::key::playNoCharacters), y,
                   opacity);

        return;
    }

    const float pitch_x = character_column_width + character_column_margin;

    const int columns = std::max(
        1, static_cast<int>((body.w + character_column_margin) / pitch_x));

    const int row_count = (static_cast<int>(count) + columns - 1) / columns;

    const float pitch_y = character_card_height + character_nickname_height +
                          character_row_margin;

    const float content_height = static_cast<float>(row_count) * pitch_y;

    const widget_id scroll_id = widget_key("play-characters-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, body, content_height);

    std::size_t index = 0;

    for (const play::player &player : room.players) {
        if (!play_present_character(room, player)) {
            continue;
        }

        const int column = static_cast<int>(index) % columns;
        const int row = static_cast<int>(index) / columns;

        ++index;

        const float x = body.x + static_cast<float>(column) * pitch_x;
        const float y = body.y + static_cast<float>(row) * pitch_y - offset;

        if (y + character_card_height + character_nickname_height < body.y ||
            y > body.bottom()) {
            continue;
        }

        const corners radius{engine::ui::theme::card_radius};
        const rect card{x, y, character_card_width, character_card_height};

        frame.draw->fill_rounded(
            card, engine::ui::theme::surface.scaled_alpha(opacity), radius);

        frame.draw->stroke(card,
                           engine::ui::theme::border.scaled_alpha(opacity),
                           radius, engine::ui::theme::stroke);

        const rect content{card.x + engine::ui::theme::stroke,
                           card.y + engine::ui::theme::stroke,
                           card.w - engine::ui::theme::stroke * 2.0f,
                           card.h - engine::ui::theme::stroke * 2.0f};

        draw_portrait(game, frame, state, player, content, opacity);

        const rect bar{content.x, content.bottom() - character_bar_height,
                       content.w, character_bar_height};

        const corners bar_radius{0.0f, 0.0f,
                                 engine::ui::theme::card_radius - 1.0f,
                                 engine::ui::theme::card_radius - 1.0f};

        frame.draw->fill_rounded(
            bar, engine::ui::theme::card_bar.scaled_alpha(opacity), bar_radius);

        frame.draw->fill(

            {content.x, bar.y - engine::ui::theme::stroke, content.w,
             engine::ui::theme::stroke},

            engine::ui::theme::card_bar_line.scaled_alpha(opacity));

        text_style name_style = engine::ui::make_text_style(
            static_cast<int>(engine::ui::theme::body_size),
            engine::ui::theme::body_text.scaled_alpha(opacity),
            text_align::Center, character_bar_height);

        name_style.ellipsis = true;

        frame.text->draw(*frame.draw, display_character_name(player), bar,
                         name_style);

        const rect nickname_body{card.x, card.y + character_card_height,
                                 character_column_width,
                                 character_nickname_height};

        text_style nickname_style = engine::ui::make_text_style(
            static_cast<int>(engine::ui::theme::small_size),
            engine::ui::theme::body_text.scaled_alpha(opacity),
            text_align::Center, character_nickname_height);

        nickname_style.ellipsis = true;

        frame.text->draw(*frame.draw, display_player_name(player),
                         nickname_body, nickname_style);
    }

    engine::ui::scroll_area_end(frame, scroll_id, body, content_height, offset,
                                opacity);
}

} // namespace

std::string_view display_character_name(const play::player &player) {
    if (player.info.observer != 0) {
        return engine::i18n::tr(engine::i18n::key::roleObserver);
    }

    if (player.info.in_game == 0) {
        return engine::i18n::tr(engine::i18n::key::characterNone);
    }

    if (!player.character.name.empty()) {
        return player.character.name;
    }

    return net::wire_text(player.info.character_name, net::name_capacity);
}

std::string_view display_player_name(const play::player &player) {
    if (play_room_role(player)) {
        return engine::i18n::tr(engine::i18n::key::roleUnclaimed);
    }

    return net::wire_text(player.info.nickname, net::name_capacity);
}

rect overlay_body(const frame_state &frame) {
    const rect area = page_area(frame);

    return {area.x, area.y + header_height + overlay_body_gap, area.w,
            area.h - header_height - overlay_body_gap};
}

void draw_play_panels(core::state &game, frame_state &frame,
                      play_state &state) {
    if (core::active_play_room(game) == nullptr) {
        return;
    }

    play::room &room = *core::active_play_room(game);

    if (!state.admin_open) {
        state.admin_modal_open = false;
        state.kick_modal_open = false;
        state.broadcast_modal_open = false;
        state.broadcast_text.clear();

        /** A playback keeps the play-script window open without the admin panel
            behind it, so its Stop control stays reachable. */
        if (!room.script.active) {
            state.script_open = false;
            state.script_add_open = false;
            state.script_delete_open = false;
            state.script_dropdown_open = false;
            state.script_teleport_dropdown_open = false;
        }
    }

    if (!room.admin_logged) {
        state.kick_modal_open = false;
        state.broadcast_modal_open = false;
        state.broadcast_text.clear();
        state.script_open = false;
        state.script_add_open = false;
        state.script_delete_open = false;
        state.script_dropdown_open = false;
        state.script_teleport_dropdown_open = false;
    }

    const bool login_open = state.admin_modal_open && state.admin_open;

    const bool kick_open =
        state.kick_modal_open && state.admin_open && room.admin_logged;

    const bool broadcast_open =
        state.broadcast_modal_open && state.admin_open && room.admin_logged;

    const bool bots_open = state.bots_open && state.admin_open;

    const bool bots_add_open = state.bots_add_open && state.admin_open;

    const bool script_open = state.script_open && room.admin_logged &&
                             (state.admin_open || room.script.active);

    const bool script_add_open = state.script_add_open && script_open;

    const bool script_delete_open = state.script_delete_open && script_open;

    const bool login_was_open = state.login_was_open;

    state.history.target = state.history_open ? 1.0f : 0.0f;
    state.characters.target = state.characters_open ? 1.0f : 0.0f;
    state.server.target = state.server_open ? 1.0f : 0.0f;
    state.admin.target = state.admin_open ? 1.0f : 0.0f;
    state.admin_login.target = login_open ? 1.0f : 0.0f;
    state.kick.target = kick_open ? 1.0f : 0.0f;
    state.broadcast.target = broadcast_open ? 1.0f : 0.0f;
    state.bots.target = bots_open ? 1.0f : 0.0f;
    state.bots_add.target = bots_add_open ? 1.0f : 0.0f;
    state.script.target = script_open ? 1.0f : 0.0f;
    state.script_add.target = script_add_open ? 1.0f : 0.0f;
    state.script_delete.target = script_delete_open ? 1.0f : 0.0f;

    advance_fade(frame, state.history);
    advance_fade(frame, state.characters);
    advance_fade(frame, state.server);
    advance_fade(frame, state.admin);
    advance_fade(frame, state.admin_login);
    advance_fade(frame, state.kick);
    advance_fade(frame, state.broadcast);
    advance_fade(frame, state.bots);
    advance_fade(frame, state.bots_add);
    advance_fade(frame, state.script);
    advance_fade(frame, state.script_add);
    advance_fade(frame, state.script_delete);

    if (state.history.current > 0.0f) {
        draw_panel(game, frame, state, state.history.current,
                   state.history_open,
                   engine::i18n::tr(engine::i18n::key::playButtonHistory),
                   draw_history);
    }

    if (state.characters.current > 0.0f) {
        draw_panel(game, frame, state, state.characters.current,
                   state.characters_open,
                   engine::i18n::tr(engine::i18n::key::playButtonCharacters),
                   draw_characters);
    }

    if (state.server.current > 0.0f) {
        draw_panel(game, frame, state, state.server.current, state.server_open,
                   engine::i18n::tr(engine::i18n::key::playButtonServer),
                   draw_server);
    }

    if (state.admin.current > 0.0f) {
        std::optional<input_block> modal_guard;

        if (login_open || kick_open || broadcast_open || bots_open ||
            bots_add_open || state.script.current > 0.0f) {
            modal_guard.emplace(frame);
        }

        draw_panel(game, frame, state, state.admin.current, state.admin_open,
                   engine::i18n::tr(engine::i18n::key::adminPanel), draw_admin);

        if (!state.admin_open) {
            state.admin_modal_open = false;
            state.kick_modal_open = false;
            state.broadcast_modal_open = false;
            state.bots_open = false;
            state.bots_add_open = false;
        }
    }

    if (state.admin_login.current > 0.0f) {
        frame.popups.push_back([&game, &frame, &state, login_open,
                                focus = login_open && !login_was_open] {
            draw_login_modal(game, frame, state, login_open, focus);
        });
    }

    if (state.kick.current > 0.0f) {
        frame.popups.push_back([&game, &frame, &state, kick_open] {
            draw_kick_modal(game, frame, state, kick_open);
        });
    }

    if (state.broadcast.current > 0.0f) {
        frame.popups.push_back([&game, &frame, &state, broadcast_open] {
            draw_broadcast_modal(game, frame, state, broadcast_open);
        });
    }

    if (state.bots.current > 0.0f) {
        frame.popups.push_back([&game, &frame, &state, bots_open] {
            draw_bots_window(game, frame, state, bots_open);
        });
    }

    if (state.bots_add.current > 0.0f) {
        frame.popups.push_back([&game, &frame, &state, bots_add_open] {
            draw_bots_add_window(game, frame, state, bots_add_open);
        });
    }

    if (state.script.current > 0.0f) {
        frame.popups.push_back([&game, &frame, &state, script_open] {
            draw_play_script_window(game, frame, state, script_open);
        });
    }

    if (state.script_add.current > 0.0f) {
        frame.popups.push_back([&game, &frame, &state, script_add_open] {
            draw_script_add_modal(game, frame, state, script_add_open);
        });
    }

    if (state.script_delete.current > 0.0f) {
        frame.popups.push_back([&game, &frame, &state, script_delete_open] {
            draw_script_delete_modal(game, frame, state, script_delete_open);
        });
    }

    if (login_was_open && !login_open) {
        state.admin_password.clear();
    }

    state.login_was_open = login_open;
}

} // namespace manotete::game::ui
