#include "manotete/game/ui/dialogue.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/text_shadow.h"

namespace manotete::game::ui {
namespace {
float style_opacity(const dialogue_style &style) {
    return std::clamp(style.opacity, 0.0F, 1.0F);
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

engine::ui::rect play_dialogue_box(const engine::ui::frame_state &frame) {
    return {
        .x = play_dialogue_side,
        .y = static_cast<float>(frame.dp_height) - play_dialogue_bottom -
             play_dialogue_height,
        .w = static_cast<float>(frame.dp_width) - (play_dialogue_side * 2.0F),
        .h = play_dialogue_height,
    };
}

engine::ui::rect dialogue_panel(engine::ui::frame_state &frame,
                                const engine::ui::rect &box,
                                const dialogue_style &style) {
    const float opacity = style_opacity(style);
    const float stroke = engine::ui::theme::stroke;

    if (style.panel && opacity > 0.0F) {
        const float inner_radius = std::max(0.0F, style.radius - stroke);

        frame.draw->fill_rounded(box.inset(stroke),
                                 style.fill.scaled_alpha(opacity),
                                 engine::ui::uniform_corners(inner_radius));

        frame.draw->stroke(box, style.border.scaled_alpha(opacity),
                           engine::ui::uniform_corners(style.radius), stroke);
    }

    return {
        .x = box.x + style.padding_x + stroke,
        .y = box.y + style.padding_top + stroke,
        .w = box.w - ((style.padding_x + stroke) * 2.0F),
        .h = box.h - style.padding_top - style.padding_bottom - (stroke * 2.0F),
    };
}

void dialogue_body(engine::ui::frame_state &frame,
                   const engine::ui::rect &content, float body_bottom,
                   std::string_view speaker, std::string_view text,
                   const typewriter *typer, const dialogue_style &style,
                   engine::ui::widget_id scroll_id) {
    const float opacity = style_opacity(style);

    if (opacity <= 0.0F) {
        return;
    }

    engine::ui::text_style name_style;
    name_style.size = style.name_size;
    name_style.face = engine::ui::font_face::Title;
    name_style.line_height = style.name_line_height;
    name_style.ellipsis = true;
    name_style.tint = style.speaker_tint.scaled_alpha(opacity);

    float name_height = 0.0F;

    if (!speaker.empty()) {
        name_height =
            frame.text->measure_height(speaker, name_style, content.w);

        const engine::ui::rect name_box{
            .x = content.x,
            .y = content.y,
            .w = content.w,
            .h = name_height,
        };

        if (style.text_shadow) {
            draw_text_shadow(frame, speaker, name_box, name_style,
                             opacity * dialogue_shadow_alpha_share);
        }

        frame.text->draw(*frame.draw, speaker, name_box, name_style);

        name_height += style.name_gap;
    }

    name_height = std::max(name_height, style.name_height);

    const float text_top = content.y + name_height;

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

    // The gutter is only taken while the text actually scrolls: a short line
    // keeps the full box width instead of paying for a bar that never shows.
    float text_width = std::max(1.0F, content.w);

    float text_height =
        frame.text->measure_height(text, body_style, text_width);

    if (engine::ui::widget_detail::scrolls(body, text_height)) {
        text_width = std::max(1.0F, content.w - style.scroll_gutter);
        text_height = frame.text->measure_height(text, body_style, text_width);
    }

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, body, text_height);

    if (!text.empty()) {
        const engine::ui::rect text_box{
            .x = body.x,
            .y = body.y - offset,
            .w = text_width,
            .h = text_height,
        };

        if (style.text_shadow) {
            draw_text_shadow(frame, text, text_box, body_style,
                             opacity * dialogue_shadow_alpha_share);
        }

        frame.text->draw(*frame.draw, text, text_box, body_style);
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, body,
        {.content_height = text_height, .offset = offset}, opacity);
}
} // namespace manotete::game::ui
