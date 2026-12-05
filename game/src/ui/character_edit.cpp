#include "mano/game/ui/screens.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/utf8.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widget_common.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/package.h"
#include "mano/game/editor/editor.h"
#include "mano/game/text/utf8.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/character_edit_expressions.h"
#include "mano/game/ui/character_edit_form.h"
#include "mano/game/ui/character_edit_layout.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/screen_assets.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

namespace {

using engine::ui::color;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::key_event;
using engine::ui::make_text_style;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float list_gap = 16.0f;
constexpr float list_padding = 16.0f;
constexpr float first_row_inset = 12.0f;
constexpr float row_step = 48.0f;
constexpr float section_margin = 20.0f;
constexpr float section_gap = 4.0f;

constexpr float persona_line = 24.0f;
constexpr float persona_padding_x = 12.0f;
constexpr float persona_padding_y = 6.0f;
constexpr int persona_box_lines = 7;
constexpr std::size_t persona_capacity = 8192;

constexpr float persona_box_height =
    persona_padding_y * 2.0f +
    static_cast<float>(persona_box_lines) * persona_line;

struct edit_boxes {
    rect panel;
    rect scroll;
    rect content;
};

/** The fixed page areas of the character editor. */
edit_boxes edit_layout(const frame_state &frame) {
    const rect panel = page_body(frame, list_gap);
    const rect scroll = panel.inset(engine::ui::theme::stroke);

    return {panel,
            scroll,

            {scroll.x + list_padding, scroll.y + list_padding,
             scroll.w - list_padding * 2.0f, scroll.h - list_padding * 2.0f}};
}

void draw_panel(frame_state &frame, const edit_boxes &boxes) {
    const corners radius{engine::ui::theme::panel_radius};

    frame.draw->fill_rounded(boxes.panel, engine::ui::theme::panel, radius);

    frame.draw->stroke(boxes.panel, engine::ui::theme::border, radius,
                       engine::ui::theme::stroke);
}

bool draw_header_action(frame_state &frame, widget_id id,
                        std::string_view label_text) {
    const rect box = header_action_box(frame, button_width(frame, label_text));

    return engine::ui::button(frame, id, box, label_text);
}

/** The line start offsets of the edited persona text, rescanned only when the
    text changed since the last scan. */
const std::vector<std::size_t> &persona_line_starts(character_state &view,
                                                    const std::string &text) {
    if (!view.persona_starts.empty() && view.persona_starts_text == text) {
        return view.persona_starts;
    }

    view.persona_starts_text = text;
    view.persona_starts.clear();
    view.persona_starts.push_back(0);

    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] == '\n') {
            view.persona_starts.push_back(index + 1);
        }
    }

    return view.persona_starts;
}

std::string_view persona_line_text(std::string_view text,
                                   const std::vector<std::size_t> &starts,
                                   std::size_t line) {
    const std::size_t begin = starts[line];

    const std::size_t end =
        line + 1 < starts.size() ? starts[line + 1] - 1 : text.size();

    return text.substr(begin, end - begin);
}

std::size_t persona_line_of(const std::vector<std::size_t> &starts,
                            std::size_t offset) {
    std::size_t line = 0;

    while (line + 1 < starts.size() && starts[line + 1] <= offset) {
        ++line;
    }

    return line;
}

std::string persona_clipboard_text() {
    char *raw = SDL_GetClipboardText();
    std::string value = raw != nullptr ? std::string(raw) : std::string();

    if (raw != nullptr) {
        SDL_free(raw);
    }

    return value;
}

/** Pins both edit offsets to the text: opening another character swaps in a
    different persona while the widget keeps the caret of the old one, and a
    stale offset would make the next edit throw. */
void clamp_persona_offsets(widget_state &state, std::size_t length) {
    state.caret = std::min(state.caret, length);
    state.anchor = std::min(state.anchor, length);
}

/** `value` cut to `room` bytes without splitting a code point, with the
    carriage returns other platforms paste dropped. */
std::string persona_insertable(std::string_view value, std::size_t room) {
    const std::size_t limit = text::utf8_prefix_length(value, room);

    std::string cleaned;
    cleaned.reserve(limit);

    for (const char item : value.substr(0, limit)) {
        if (item != '\r') {
            cleaned.push_back(item);
        }
    }

    return cleaned;
}

void place_persona_caret(const frame_state &frame, const rect &content,
                         const text_style &style, const std::string &text,
                         const std::vector<std::size_t> &starts,
                         widget_state &state) {
    std::size_t line = 0;
    float top = content.y - state.scroll;

    while (line + 1 < starts.size()) {
        const float height = frame.text->measure_height(
            persona_line_text(text, starts, line), style, content.w);

        if (frame.mouse.y < top + height) {
            break;
        }

        top += height;
        ++line;
    }

    state.caret = starts[line] +
                  frame.text->caret_index(persona_line_text(text, starts, line),
                                          style, frame.mouse.x - content.x);

    state.anchor = state.caret;
}

bool edit_persona_text(frame_state &frame, character_state &view,
                       std::string &text, const text_style &style,
                       widget_state &state) {
    bool changed = false;

    auto erase_selection = [&] {
        const std::size_t begin = std::min(state.caret, state.anchor);
        const std::size_t end = std::max(state.caret, state.anchor);

        if (begin == end) {
            return false;
        }

        text.erase(begin, end - begin);
        state.caret = begin;
        state.anchor = begin;
        changed = true;

        return true;
    };

    auto insert = [&](std::string_view value) {
        if (value.empty()) {
            return;
        }

        erase_selection();

        const std::size_t room =
            text.size() < persona_capacity ? persona_capacity - text.size() : 0;

        const std::string cleaned = persona_insertable(value, room);

        text.insert(state.caret, cleaned);
        state.caret += cleaned.size();
        state.anchor = state.caret;
        changed = true;
    };

    // The input method owns the keys while it is composing.
    if (frame.composition.empty()) {
        for (const key_event &key : frame.keys) {
            const bool select = (key.modifiers & SDL_KMOD_SHIFT) != 0;
            const bool command = (key.modifiers & SDL_KMOD_CTRL) != 0;

            const std::vector<std::size_t> &starts =
                persona_line_starts(view, text);

            const std::size_t line = persona_line_of(starts, state.caret);

            switch (key.keycode) {
            case SDLK_BACKSPACE:
                if (!erase_selection() && state.caret > 0) {
                    const std::size_t begin =
                        engine::core::utf8_previous(text, state.caret);

                    text.erase(begin, state.caret - begin);
                    state.caret = begin;
                    state.anchor = begin;
                    changed = true;
                }

                break;
            case SDLK_DELETE:
                if (!erase_selection() && state.caret < text.size()) {
                    const std::size_t end =
                        engine::core::utf8_next(text, state.caret);

                    text.erase(state.caret, end - state.caret);
                    changed = true;
                }

                break;
            case SDLK_LEFT:
                if (command) {
                    state.caret = starts[line];
                } else {
                    state.caret =
                        engine::core::utf8_previous(text, state.caret);
                }

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            case SDLK_RIGHT:
                if (command) {
                    state.caret = line + 1 < starts.size()
                                      ? starts[line + 1] - 1
                                      : text.size();
                } else {
                    state.caret = engine::core::utf8_next(text, state.caret);
                }

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            case SDLK_UP:
            case SDLK_DOWN: {
                if (key.keycode == SDLK_UP && line == 0) {
                    break;
                }

                if (key.keycode == SDLK_DOWN && line + 1 >= starts.size()) {
                    break;
                }

                const std::size_t column = state.caret - starts[line];

                const float x = frame.text->caret_offset(
                    persona_line_text(text, starts, line), style, column);

                const std::size_t target =
                    key.keycode == SDLK_UP ? line - 1 : line + 1;

                state.caret =
                    starts[target] +
                    frame.text->caret_index(
                        persona_line_text(text, starts, target), style, x);

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            }
            case SDLK_HOME:
                state.caret = starts[line];

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            case SDLK_END:
                state.caret = line + 1 < starts.size() ? starts[line + 1] - 1
                                                       : text.size();

                if (!select) {
                    state.anchor = state.caret;
                }

                break;
            case SDLK_A:
                if (command) {
                    state.anchor = 0;
                    state.caret = text.size();
                }

                break;
            case SDLK_C:
            case SDLK_X:
                if (command && state.caret != state.anchor) {
                    const std::size_t begin =
                        std::min(state.caret, state.anchor);

                    const std::size_t end = std::max(state.caret, state.anchor);

                    SDL_SetClipboardText(
                        text.substr(begin, end - begin).c_str());

                    if (key.keycode == SDLK_X) {
                        erase_selection();
                    }
                }

                break;
            case SDLK_V:
                if (command) {
                    insert(persona_clipboard_text());
                }

                break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                erase_selection();

                if (text.size() < persona_capacity) {
                    text.insert(state.caret, 1, '\n');
                    ++state.caret;
                    state.anchor = state.caret;
                    changed = true;
                }

                break;
            default:
                break;
            }
        }
    }

    if (!frame.text_input.empty()) {
        insert(frame.text_input);
        frame.text_input.clear();
    }

    return changed;
}

/** Draws the persona editor box: a fixed height block that wraps the text,
    takes focus on click, keeps its own caret and scrolls the lines inside
    itself once they outgrow the box; reports whether the text changed. */
bool persona_text_area(frame_state &frame, widget_id id, const rect &box,
                       character_state &view, std::string &text) {
    widget_state &state = frame.state(id);
    const bool hot = frame.hot(box);
    bool clicked = false;

    const bool focused =
        frame.focus_id == id && frame.interactive && !frame.blocked;

    const rect content =
        box.inset(engine::ui::theme::stroke + persona_padding_x,
                  engine::ui::theme::stroke + persona_padding_y,
                  engine::ui::theme::stroke + persona_padding_x,
                  engine::ui::theme::stroke + persona_padding_y);

    text_style style = make_text_style(18, engine::ui::theme::body_text,
                                       text_align::Left, persona_line);

    style.wrap = true;

    clamp_persona_offsets(state, text.size());

    // An unfocused field drops its selection, or a click elsewhere leaves a
    // hidden range to erase on the next edit.
    if (!focused && state.caret != state.anchor) {
        state.anchor = state.caret;
    }

    if (frame.mouse_pressed && frame.pressed_id == 0 && !hot &&
        frame.focus_id == id) {
        frame.focus_id = 0;
    }

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        frame.focus_id = id;
        frame.focus_clicked = true;
        clicked = true;

        place_persona_caret(frame, content, style, text,
                            persona_line_starts(view, text), state);
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
    }

    bool changed = false;

    if (focused) {
        changed = edit_persona_text(frame, view, text, style, state);
        clamp_persona_offsets(state, text.size());
    }

    const bool selecting = focused && state.caret != state.anchor;

    const float blink = engine::ui::caret_opacity(
        frame, state, focused || clicked, selecting,
        clicked || !frame.keys.empty() || !frame.text_input.empty() ||
            !frame.composition.empty());

    frame.approach(state.focus, focused ? 1.0f : 0.0f, 8.0f);

    const color face = engine::ui::mix(
        engine::ui::theme::input, engine::ui::theme::input_focus, state.focus);

    const color line =
        engine::ui::mix(engine::ui::theme::border,
                        engine::ui::theme::border_focus, state.focus);

    const corners radius{engine::ui::theme::input_radius};

    frame.draw->fill_rounded(box, face, radius);

    frame.draw->stroke(box, line, radius, engine::ui::theme::stroke);

    frame.draw->push_clip(content);

    const std::vector<std::size_t> &starts = persona_line_starts(view, text);
    float y = content.y - state.scroll;
    float caret_top = 0.0f;
    const std::size_t caret_line = persona_line_of(starts, state.caret);

    float content_total = 0.0f;

    for (std::size_t row = 0; row < starts.size(); ++row) {
        content_total += std::max(
            frame.text->measure_height(persona_line_text(text, starts, row),
                                       style, content.w),
            persona_line);
    }

    // The box owns the wheel once its lines overflow it, or the page would
    // scroll underneath while the caret sits in the box.
    const float scroll_maximum = std::max(0.0f, content_total - content.h);

    if (scroll_maximum > 0.0f && frame.interactive && !frame.blocked &&
        frame.hot(box) && frame.wheel != 0.0f && !frame.wheel_used) {
        state.scroll -= frame.wheel * engine::ui::wheel_step;
        frame.wheel_used = true;
    }

    for (std::size_t row = 0; row < starts.size(); ++row) {
        const std::string_view segment = persona_line_text(text, starts, row);

        if (row == caret_line) {
            caret_top = y;
        }

        frame.text->draw(*frame.draw, segment,
                         {content.x, y, content.w, persona_line * 64.0f},

                         style);

        const float height =
            frame.text->measure_height(segment, style, content.w);

        y += std::max(height, persona_line);
    }

    const float total = y - content.y + state.scroll;
    const float maximum = std::max(0.0f, total - content.h);

    if (focused) {
        const float caret_bottom = caret_top + persona_line;

        // `caret_top` already carries the current scroll, so only the part
        // that falls outside the box moves the scroll offset.
        if (caret_top < content.y) {
            state.scroll -= content.y - caret_top;
        } else if (caret_bottom > content.bottom()) {
            state.scroll += caret_bottom - content.bottom();
        }
    }

    state.scroll = std::clamp(state.scroll, 0.0f, maximum);

    const std::size_t column = state.caret - starts[caret_line];

    const float x = frame.text->caret_offset(
        persona_line_text(text, starts, caret_line), style, column);

    if (focused) {
        frame.text_focus_id = id;
        frame.text_focus_box = box;
        frame.text_focus_cursor = content.x + x - box.x;

        frame.text_focus_caret = {content.x + x, caret_top - state.scroll, 1.0f,
                                  persona_line};

        if (!frame.composition.empty()) {
            frame.text->draw(*frame.draw, frame.composition,

                             {content.x + x, caret_top - state.scroll,
                              content.w - x, persona_line},

                             style);
        }
    }

    if (blink > 0.0f) {
        frame.draw->fill(
            {content.x + x, caret_top - state.scroll, 1.0f, persona_line},

            engine::ui::theme::body_text.scaled_alpha(blink));
    }

    frame.draw->pop_clip();

    return changed;
}

/** Draws the persona row: the localized label left and the fixed height
    editor box bound to the character right, saving on every edit like the
    other directly bound fields. */
void draw_persona_field(core::state &game, frame_state &frame,
                        character_state &view, data::character &entry,
                        const rect &content, const edit_metrics &metrics) {
    const row_boxes row = split_row(content, metrics.persona_top);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::characterPersona));

    const rect box{row.control.x, metrics.persona_top, row.control.w,
                   persona_box_height};

    if (persona_text_area(frame, widget_key("char-persona"), box, view,
                          entry.persona)) {
        game.data->character_save(entry);
    }
}

edit_metrics measure_edit(const frame_state &frame, const edit_boxes &boxes,
                          std::size_t expressions, bool has_message) {
    const rect &content = boxes.content;

    edit_metrics metrics;

    metrics.name_top = content.y + first_row_inset;
    metrics.color_top = metrics.name_top + row_step;
    metrics.gender_top = metrics.color_top + row_step;
    metrics.humanoid_top = metrics.gender_top + row_step;
    metrics.tts_top = metrics.humanoid_top + row_step;
    metrics.persona_top = metrics.tts_top + row_step;

    metrics.section_top =
        metrics.persona_top + persona_box_height + section_margin;

    metrics.grid_top = metrics.section_top + section_height + section_gap;
    metrics.grid_height = measure_card_grid(content, expressions, true).height;
    metrics.voice_top = metrics.grid_top + metrics.grid_height + body_gap;
    metrics.fish_id_top = metrics.voice_top + row_step;

    const engine::ui::text_style style =
        engine::ui::make_text_style(18, engine::ui::theme::body_text);

    const float line = frame.text->line_height(style);

    // The scroll area measures from its own top edge, so the padding above and
    // below the rows is part of the range and the last row stays off the edge.
    metrics.content_height = metrics.fish_id_top + engine::ui::row_height -
                             boxes.scroll.y + list_padding;

    if (has_message) {
        metrics.content_height += body_gap + line;
    }

    return metrics;
}

} // namespace

void draw_character_edit(core::state &game) {
    frame_state &frame = game.ui->frame();

    if (game.character_view == nullptr) {
        game.character_view = std::make_unique<character_state>();
    }

    character_state &view = *game.character_view;
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    if (entry == nullptr) {
        frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);
        editor::enter_character_list(game);

        return;
    }

    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    if (!view.expressions_ready) {
        view.expressions_ready =
            screen_assets_ready(game, core::screen::CharacterEdit);
    }

    if (view.synced_character != editor.character_index ||
        view.synced_id != entry->id) {
        sync_character(game, view, *entry);

        // The persona box keeps its caret and scroll under one widget id, so
        // opening another character resets them, or they would carry over to
        // the other character's text.
        widget_state &persona = frame.state(widget_key("char-persona"));

        persona.caret = 0;
        persona.anchor = 0;
        persona.scroll = 0.0f;
        persona.scroll_shown = 0.0f;
    }

    view.expression_modal.target = editor.expression_modal_open ? 1.0f : 0.0f;
    view.terms_modal.target = editor.terms_modal_open ? 1.0f : 0.0f;
    view.delete_modal.target = game.delete_confirm_open ? 1.0f : 0.0f;

    view.package_message_modal.target =
        game.package_modal_active == core::package_modal::Message ? 1.0f : 0.0f;

    advance_fade(frame, view.expression_modal);
    advance_fade(frame, view.terms_modal);
    advance_fade(frame, view.delete_modal);
    advance_fade(frame, view.package_message_modal);

    const bool overlay = overlay_blocking(game);

    const bool blocking =
        overlay || editor.expression_modal_open || editor.terms_modal_open ||
        game.delete_confirm_open ||
        game.package_modal_active != core::package_modal::None ||
        view.expression_modal.current > 0.0f ||
        view.terms_modal.current > 0.0f || view.delete_modal.current > 0.0f ||
        view.package_message_modal.current > 0.0f;

    if (blocking) {
        view.gender_open = false;
        view.tts_open = false;
    }

    const edit_boxes boxes = edit_layout(frame);

    const edit_metrics metrics = measure_edit(
        frame, boxes, entry->expressions.size(), editor.message[0] != '\0');

    std::optional<input_block> guard;

    if (blocking) {
        guard.emplace(frame);
    }

    if (frame.interactive && escape_pressed(frame)) {
        if (frame.focus_id != 0) {
            consume_escape(frame);
            frame.focus_id = 0;
        } else if (view.gender_open || view.tts_open) {
            consume_escape(frame);
            view.gender_open = false;
            view.tts_open = false;
        }
    }

    if (page_header(frame,
                    engine::i18n::tr(engine::i18n::key::characterEdit))) {
        close_terms_modal(game);
        core::set_screen(game, core::screen::CharacterList);
    }

    if (draw_header_action(frame, widget_key("char-export"),
                           engine::i18n::tr(engine::i18n::key::commonExport))) {
        core::open_save_dialog(
            game, core::dialog_kind::CharacterExport,
            engine::i18n::key::packageFilterCharacter, "manocharacter",
            core::package_export_filename(entry->name, entry->id,
                                          data::character_package_extension));
    }

    draw_panel(frame, boxes);

    if (view.expressions.dragging && view.expressions.touch_drag) {
        frame.touch.panning = false;
        frame.touch.pan_delta = {};
    }

    const float scroll_offset =
        engine::ui::scroll_area(frame, widget_key("char-edit-scroll"),
                                boxes.scroll, metrics.content_height);

    const rect content = boxes.content;
    edit_metrics shifted = metrics;
    shifted.name_top -= scroll_offset;
    shifted.color_top -= scroll_offset;
    shifted.gender_top -= scroll_offset;
    shifted.humanoid_top -= scroll_offset;
    shifted.tts_top -= scroll_offset;
    shifted.persona_top -= scroll_offset;
    shifted.section_top -= scroll_offset;
    shifted.grid_top -= scroll_offset;
    shifted.voice_top -= scroll_offset;
    shifted.fish_id_top -= scroll_offset;

    {
        panel_block panel(frame);

        draw_fields(game, frame, view, *entry, content, shifted, panel);

        draw_persona_field(game, frame, view, *entry, content, shifted);

        draw_fish_voice(game, frame, *entry, content, shifted);

        draw_expressions(game, frame, view, *entry, content, shifted,
                         view.expressions_ready);

        draw_voice_sample(game, frame, *entry, content, shifted);
    }

    engine::ui::scroll_area_end(frame, widget_key("char-edit-scroll"),
                                boxes.scroll, metrics.content_height,
                                scroll_offset);

    guard.reset();

    if (view.expression_modal.current > 0.0f) {
        draw_expression_modal(game, frame, view.expression_modal.current,
                              editor.expression_modal_open && !overlay);
    }

    if (view.terms_modal.current > 0.0f) {
        draw_terms_modal(game, frame, view.terms_modal.current,
                         editor.terms_modal_open && !overlay);
    }

    update_dialogs(game, frame, view);
}

} // namespace mano::game::ui
