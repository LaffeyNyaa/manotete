#include "manotete/game/ui/screen.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/text/utf8.h"

namespace manotete::game::ui {
namespace {
std::size_t buffer_length(std::span<const char> buffer) {
    const std::string_view text{buffer.data(), buffer.size()};
    const std::size_t terminator = text.find('\0');
    return terminator == std::string_view::npos ? text.size() : terminator;
}

constexpr float back_minimum_width = 146.0F;
constexpr float title_gap = 12.0F;
constexpr float title_padding = 10.0F;
constexpr float title_bar_width = 3.0F;
constexpr float title_size = 26;
constexpr float header_action_height = 38.0F;

/// Views find their key without building a string first.
struct path_hash {
    using is_transparent = void;

    std::size_t operator()(std::string_view path) const {
        return std::hash<std::string_view>{}(path);
    }
};

/// A screen asks for the same asset paths every frame, and the join behind the
/// resolution only moves when the store switches its user directory.
struct relative_paths {
    static relative_paths &instance() {
        static relative_paths paths;
        return paths;
    }

    const std::string &resolve(core::state &game, std::string_view relative) {
        const std::string &directory = game.data->user_dir();

        if (directory != root) {
            entries.clear();
            root = directory;
        }

        const auto found = entries.find(relative);

        if (found != entries.end()) {
            return found->second;
        }

        if (entries.size() >= memo_limit) {
            entries.clear();
        }

        const std::string joined =
            core::absolute_path(game, std::string(relative));

        return entries.emplace(std::string(relative), joined).first->second;
    }

    static constexpr std::size_t memo_limit = 4096;

    std::string root;

    std::unordered_map<std::string, std::string, path_hash, std::equal_to<>>
        entries;
};
} // namespace

rect page_area(const frame_state &frame) {
    return rect{
        .x = page_padding_x,
        .y = page_padding_y,
        .w = static_cast<float>(frame.dp_width) - (page_padding_x * 2.0F),
        .h = static_cast<float>(frame.dp_height) - (page_padding_y * 2.0F),
    };
}

rect page_body(const frame_state &frame, float gap) {
    const rect area = page_area(frame);

    return {
        .x = area.x,
        .y = area.y + header_height + gap,
        .w = area.w,
        .h = area.h - header_height - gap,
    };
}

page_boxes page_panel_boxes(const frame_state &frame,
                            const page_insets &insets) {
    const float padding = insets.padding;
    const rect panel = page_body(frame, insets.gap);
    const rect scroll = panel.inset(engine::ui::theme::stroke);

    return {
        .panel = panel,
        .scroll = scroll,

        .content =
            {
                .x = scroll.x + padding,
                .y = scroll.y + padding,
                .w = scroll.w - (padding * 2.0F),
                .h = scroll.h - (padding * 2.0F),
            },
    };
}

rect header_action_box(const frame_state &frame, float width) {
    return {
        .x = static_cast<float>(frame.dp_width) - header_action_margin - width,
        .y = page_padding_y,
        .w = width,
        .h = header_action_height,
    };
}

void page_panel(frame_state &frame, const rect &box) {
    engine::ui::panel_surface(
        frame, box,
        {.face = engine::ui::theme::panel, .line = engine::ui::theme::border});
}

float button_width(const frame_state &frame, std::string_view label,
                   const button_metrics &metrics) {
    const engine::ui::text_style style =
        engine::ui::make_text_style(metrics.size, engine::ui::theme::body_text,
                                    engine::ui::text_align::Left);

    return frame.text->measure(label, style) +
           ((metrics.padding + engine::ui::theme::stroke) * 2.0F);
}

rect button_box(const frame_state &frame, engine::ui::point at,
                std::string_view label, const button_metrics &metrics) {
    const float width = button_width(frame, label, metrics);
    return rect{.x = at.x, .y = at.y, .w = width, .h = metrics.height};
}

bool draw_header_action(frame_state &frame, widget_id id,
                        std::string_view label) {
    return engine::ui::button(
        frame, id, header_action_box(frame, button_width(frame, label)), label);
}

bool page_header(frame_state &frame, std::string_view title, bool back_enabled,
                 float alpha) {
    const rect body = page_area(frame);
    const float opacity = std::clamp(alpha, 0.0F, 1.0F);

    const std::string_view back =
        engine::i18n::tr(engine::i18n::key::commonBack);

    const float back_width =
        std::max(back_minimum_width, button_width(frame, back));

    const rect back_box{
        .x = body.x,
        .y = body.y,
        .w = back_width,
        .h = header_height,
    };

    engine::ui::button_style style;
    style.disabled = !back_enabled;
    style.alpha = opacity;

    const bool pressed = engine::ui::button(frame, widget_key("page-back"),
                                            back_box, back, style);

    if (back_enabled && frame.interactive && !frame.blocked &&
        consume_escape(frame)) {
        if (frame.focus_id != 0) {
            frame.focus_id = 0;
            return false;
        }

        return true;
    }

    if (title.empty()) {
        return pressed;
    }

    const float title_left = back_box.right() + title_gap;
    const float text_left = title_left + title_padding + title_bar_width;

    engine::ui::text_style title_style = engine::ui::make_text_style(
        static_cast<int>(title_size),
        engine::ui::theme::body_text.scaled_alpha(opacity),
        engine::ui::text_align::Left, header_height,
        engine::ui::font_face::Title);

    frame.text->draw(*frame.draw, title,
                     {
                         .x = text_left,
                         .y = body.y,
                         .w = body.right() - text_left,
                         .h = header_height,
                     },
                     title_style);

    return pressed;
}

float label(frame_state &frame, const rect &box, std::string_view text,
            int size, const engine::ui::color &tint,
            engine::ui::text_align align) {
    const engine::ui::text_style style =
        engine::ui::make_text_style(size, tint, align, box.h);

    return frame.text->draw(*frame.draw, text, box, style);
}

float label_elided(frame_state &frame, const rect &box, std::string_view text,
                   int size, const engine::ui::color &tint,
                   engine::ui::text_align align) {
    const engine::ui::text_style style =
        engine::ui::make_text_style(size, tint, align, box.h);

    std::string shown;
    frame.text->elide(text, style, box.w, shown);

    return frame.text->draw(*frame.draw, shown, box, style);
}

void field_label(frame_state &frame, const rect &box, std::string_view text,
                 float alpha, float shift) {
    label(frame, {.x = box.x, .y = box.y + shift, .w = box.w, .h = box.h}, text,
          static_cast<int>(engine::ui::theme::small_size),
          engine::ui::theme::secondary.scaled_alpha(alpha));
}

float image::aspect() const {
    if (width <= 0 || height <= 0) {
        return 1.0F;
    }

    return static_cast<float>(width) / static_cast<float>(height);
}

image load_image(core::state &game, std::string_view relative) {
    image loaded;

    if (relative.empty() || game.assets == nullptr) {
        return loaded;
    }

    const std::string &path =
        relative_paths::instance().resolve(game, relative);

    loaded.texture = game.assets->texture(path);

    if (loaded.texture != engine::gpu::texture_none) {
        const std::pair<int, int> size = game.gpu->texture_size(loaded.texture);
        loaded.width = size.first;
        loaded.height = size.second;
    }

    return loaded;
}

void draw_image(frame_state &frame, const image &asset, const rect &box,
                const engine::ui::image_style &style) {
    if (asset.texture == engine::gpu::texture_none) {
        return;
    }

    frame.draw->image(asset.texture, box, style, asset.aspect());
}

std::string buffer_text(std::span<const char> buffer) {
    if (buffer.empty()) {
        return {};
    }

    return {buffer.data(), buffer_length(buffer)};
}

std::string &field_text(std::unordered_map<widget_id, std::string> &texts,
                        widget_id id, std::span<const char> buffer) {
    std::string &text = texts[id];

    if (buffer.empty()) {
        text.clear();
    } else {
        text.assign(buffer.data(), buffer_length(buffer));
    }

    return text;
}

void store_text(std::span<char> buffer, std::string_view value) {
    if (buffer.empty()) {
        return;
    }

    // A field buffer that cut a multi-byte sequence in half hands the layout a
    // dangling lead byte to measure and bake, so a truncation keeps only the
    // code points that fit whole.
    const std::size_t length =
        text::utf8_prefix_length(value, buffer.size() - 1);

    std::copy_n(value.begin(), length, buffer.begin());
    buffer.subspan(length, 1).front() = '\0';
}

namespace {
bool key_pressed(const frame_state &frame, SDL_Keycode key) {
    if (frame.blocked) {
        return false;
    }

    return std::ranges::any_of(
        frame.keys, [key](const engine::ui::key_event &event) {
            return !event.repeat &&
                   event.keycode == static_cast<std::uint32_t>(key);
        });
}
} // namespace

bool escape_pressed(const frame_state &frame) {
    return key_pressed(frame, SDLK_ESCAPE) || key_pressed(frame, SDLK_AC_BACK);
}

bool consume_escape(frame_state &frame) {
    if (frame.blocked) {
        return false;
    }

    const bool escape = frame.consume_key(SDLK_ESCAPE);
    const bool android = frame.consume_key(SDLK_AC_BACK);

    return escape || android;
}

bool enter_pressed(const frame_state &frame) {
    return key_pressed(frame, SDLK_RETURN) || key_pressed(frame, SDLK_KP_ENTER);
}

void advance_fade(frame_state &frame, fade &value) {
    if (value.settled()) {
        return;
    }

    value.advance(frame.dt);
}
} // namespace manotete::game::ui
