#include "manotete/game/ui/dialogue.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/dialogue_types.h"
#include "manotete/game/ui/text_shadow.h"
#include "manotete/game/ui/typewriter.h"

namespace manotete::game::ui {
namespace {
/// The fade and caption band of the scrolling body, bundled so the two
/// adjacent floats cannot trade places at a call site.
struct text_body_layout {
    float opacity;
    float name_height;
};

float style_opacity(const dialogue_style &style) {
    return std::clamp(style.opacity, 0.0F, 1.0F);
}

/// @param frame Current UI frame whose text surface draws the caption.
/// @param content Inner dialogue box.
/// @param speaker Localized speaker name, empty when no caption is shown.
/// @param style Visual style of the dialogue panel.
/// @param opacity Clamped opacity applied to the caption.
/// @return Reserved vertical height of the caption row.
/// @throws std::bad_alloc when measuring or drawing allocates text state.
float draw_speaker(engine::ui::frame &frame, const engine::ui::rect &content,
                   std::string_view speaker, const dialogue_style &style,
                   float opacity) {
    engine::ui::text_style name_style;
    name_style.size = style.name_size;
    name_style.face = engine::ui::font_face::Title;
    name_style.line_height = style.name_line_height;
    name_style.ellipsis = true;
    name_style.tint = style.speaker_tint.scaled_alpha(opacity);
    float name_height = 0.0F;

    if (!speaker.empty()) {
        name_height = frame.surfaces().text().measure_height(
            speaker, name_style, content.w);

        const engine::ui::rect name_box{
            .x = content.x,
            .y = content.y,
            .w = content.w,
            .h = name_height,
        };

        if (style.text_shadow) {
            text_shadow_helpers::draw_text_shadow(
                frame, speaker, name_box, name_style,
                opacity * dialogue_shadow_alpha_share);
        }

        frame.surfaces().text().draw(frame.surfaces().draw(), speaker, name_box,
                                     name_style);

        name_height += style.name_gap;
    }

    return std::max(name_height, style.name_height);
}

/// @param frame Current UI frame whose text surface draws the body.
/// @param content Inner dialogue box.
/// @param body_bottom Lower bound of the text area.
/// @param text Dialogue text to render.
/// @param typer Optional typewriter controlling how many codepoints appear.
/// @param style Visual style of the dialogue panel.
/// @param scroll_id Widget id keeping the body's scroll offset.
/// @param layout Clamped opacity and vertical height reserved for the caption.
/// @throws std::bad_alloc when measuring or drawing allocates text state.
void draw_text_body(engine::ui::frame &frame, const engine::ui::rect &content,
                    float body_bottom, std::string_view text,
                    const typewriter *typer, const dialogue_style &style,
                    engine::ui::widget_id scroll_id,
                    const text_body_layout &layout) {
    const float opacity = layout.opacity;
    const float text_top = content.y + layout.name_height;
    engine::ui::text_style body_style;
    body_style.size = style.text_size;
    body_style.wrap = true;
    body_style.line_height = style.text_line_height;
    body_style.tint = engine::ui::theme::body_text.scaled_alpha(opacity);

    if (typer != nullptr) {
        body_style.reveal = typer->shown;
    }

    const engine::ui::rect body{
        .x = content.x,
        .y = text_top,
        .w = content.w,
        .h = std::max(1.0F, body_bottom - text_top),
    };

    float text_width = std::max(1.0F, content.w);

    float text_height =
        frame.surfaces().text().measure_height(text, body_style, text_width);

    if (engine::ui::scrolls(body, text_height)) {
        text_width = std::max(1.0F, content.w - style.scroll_gutter);

        text_height = frame.surfaces().text().measure_height(text, body_style,
                                                             text_width);
    }

    const float offset =
        frame.scrolling().scroll_area(scroll_id, body, text_height);

    if (!text.empty()) {
        const engine::ui::rect text_box{
            .x = body.x,
            .y = body.y - offset,
            .w = text_width,
            .h = text_height,
        };

        if (style.text_shadow) {
            text_shadow_helpers::draw_text_shadow(
                frame, text, text_box, body_style,
                opacity * dialogue_shadow_alpha_share);
        }

        frame.surfaces().text().draw(frame.surfaces().draw(), text, text_box,
                                     body_style);
    }

    frame.scrolling().scroll_area_end(
        scroll_id, body, {.content_height = text_height, .offset = offset},
        opacity);
}
} // namespace

void typewriter::reset(std::size_t codepoints) {
    shown = 0.0F;
    length = codepoints;
}

void typewriter::advance(float delta) {
    const auto end = static_cast<float>(length);

    if (shown < end) {
        shown = std::min(end, shown + (dialogue_typing_speed * delta));
    }
}

void typewriter::finish() { shown = static_cast<float>(length); }

bool typewriter::complete() const {
    return shown >= static_cast<float>(length);
}

engine::ui::rect play_dialogue_box(const engine::ui::frame &frame) {
    return {
        .x = play_dialogue_side,
        .y = static_cast<float>(frame.metrics().dp_height()) -
             play_dialogue_bottom - play_dialogue_height,
        .w = static_cast<float>(frame.metrics().dp_width()) -
             (play_dialogue_side * 2.0F),
        .h = play_dialogue_height,
    };
}

engine::ui::rect dialogue_helpers::dialogue_panel(engine::ui::frame &frame,
                                                  const engine::ui::rect &box,
                                                  const dialogue_style &style) {
    const float opacity = style_opacity(style);
    const float stroke = engine::ui::theme::stroke;

    if (style.panel && opacity > 0.0F) {
        const float inner_radius = std::max(0.0F, style.radius - stroke);

        frame.surfaces().draw().fill_rounded(
            box.inset(stroke), style.fill.scaled_alpha(opacity),
            engine::ui::uniform_corners(inner_radius));

        frame.surfaces().draw().stroke(
            box, style.border.scaled_alpha(opacity),
            engine::ui::uniform_corners(style.radius), stroke);
    }

    return {
        .x = box.x + style.padding_x + stroke,
        .y = box.y + style.padding_top + stroke,
        .w = box.w - ((style.padding_x + stroke) * 2.0F),
        .h = box.h - style.padding_top - style.padding_bottom - (stroke * 2.0F),
    };
}

void dialogue_helpers::dialogue_body(
    engine::ui::frame &frame, const engine::ui::rect &content,
    float body_bottom, const dialogue_lines &lines, const typewriter *typer,
    const dialogue_style &style, engine::ui::widget_id scroll_id) {
    const float opacity = style_opacity(style);

    if (opacity <= 0.0F) {
        return;
    }

    const float name_height =
        draw_speaker(frame, content, lines.speaker, style, opacity);

    draw_text_body(frame, content, body_bottom, lines.text, typer, style,
                   scroll_id,
                   {
                       .opacity = opacity,
                       .name_height = std::max(name_height, style.name_height),
                   });
}
} // namespace manotete::game::ui
