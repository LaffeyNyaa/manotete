#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_key;

constexpr float channel_label_width = 24.0F;
constexpr float channel_input_width = 76.0F;
constexpr float channel_gap = 8.0F;

/// Draws centered text that may overflow its narrow column, so it must be
/// painted after the widgets it overlaps.
struct character_edit_color_local {
    static void centered_label(frame &frame, float center_x, const rect &row,
                               std::string_view text, int size, color tint);
};

void character_edit_color_local::centered_label(frame &frame, float center_x,
                                                const rect &row,
                                                std::string_view text, int size,
                                                color tint) {
    const text_style style =
        engine::ui::make_text_style(size, engine::ui::theme::body_text);

    const float width = frame.surfaces().text().measure(text, style) + 4.0F;

    screen_helpers::label(
        frame,
        {.x = center_x - (width * 0.5F), .y = row.y, .w = width, .h = row.h},
        text, size, tint, text_align::Center);
}
} // namespace

void ui::editor_host::draw_color_channels(frame &frame, character_state &view,
                                          data::character &entry,
                                          const rect &control,
                                          float top) const {
    core::game &game = owner();

    struct channel {
        std::array<char, 4> *buffer = nullptr;
        std::uint8_t *value = nullptr;
        std::string_view label_key;
    };

    const std::array<channel, 3> channels{
        {
            {
                .buffer = &view.red,
                .value = &entry.color.at(0),
                .label_key = engine::i18n::key::colorRed,
            },
            {
                .buffer = &view.green,
                .value = &entry.color.at(1),
                .label_key = engine::i18n::key::colorGreen,
            },
            {
                .buffer = &view.blue,
                .value = &entry.color.at(2),
                .label_key = engine::i18n::key::colorBlue,
            },
        },
    };

    float x = control.x + channel_label_width;
    bool color_changed = false;

    for (std::size_t index = 0; index < channels.size(); ++index) {
        const channel &item = channels.at(index);

        const bool changed =
            screen_helpers::text_field(frame, widget_key("char-channel", index),
                                       {
                                           .x = x,
                                           .y = top,
                                           .w = channel_input_width,
                                           .h = engine::ui::row_height,
                                       },
                                       game.field_texts(), *item.buffer,
                                       item.buffer->size() - 1, 1.0F,
                                       engine::ui::text_charset::Digits)
                .changed;

        if (changed) {
            const std::optional<int> value =
                editor::parse_channel_value(item.buffer->data());

            if (!value.has_value()) {
                const std::string_view invalid =
                    engine::i18n::tr(engine::i18n::key::characterColorInvalid);

                editor::set_message(game.character_editor().message.data(),
                                    invalid);
            } else {
                const std::string_view color_error =
                    engine::i18n::tr(engine::i18n::key::characterColorInvalid);

                if (std::string_view(game.character_editor().message.data()) ==
                    color_error) {
                    game.character_editor().message.at(0) = '\0';
                }

                if (std::cmp_not_equal(*item.value, *value)) {
                    *item.value = static_cast<std::uint8_t>(*value);
                    color_changed = true;
                }
            }
        }

        x += channel_input_width + channel_label_width + channel_gap;
    }

    if (color_changed) {
        std::ignore = game.data()->character_save(entry);
    }

    x = control.x;

    for (const auto &channel : channels) {
        character_edit_color_local::centered_label(
            frame, x + (channel_label_width * 0.5F),
            {
                .x = x,
                .y = top,
                .w = channel_label_width,
                .h = engine::ui::row_height,
            },
            engine::i18n::tr(channel.label_key), engine::ui::theme::small_size,
            engine::ui::theme::secondary);

        x += channel_label_width + channel_input_width + channel_gap;
    }
}
} // namespace manotete::game::ui
