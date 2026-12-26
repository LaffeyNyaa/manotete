#include "manotete/game/ui/menu_page.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/github_icon_embedded.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/menu_internal_types.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;

constexpr float button_height = 46.0F;
constexpr float button_step = 56.0F;
constexpr float first_row_margin = 10.0F;
constexpr int menu_font = 20;

/// The menu hangs over the backdrop recording, so its buttons keep a
/// see-through face at a constant share while their borders and labels stay
/// solid.
constexpr float menu_face_alpha = 0.5F;

/// The top edge of a column of `count` rows whose last row ends at `bottom`.
/// The menu keeps its reference spacing, but every column hangs from the
/// frame's own height: the boost shrinks the dp frame, and a bottom pinned to
/// the old 720 reference buries a row under the edge.
/// @param bottom Scalar value in bottom, in the units of the surrounding
/// layout.
/// @param count Number of entries or repetitions requested; zero produces none.
/// @return Computed value in the units of the surrounding layout.
float column_top(float bottom, std::size_t count) {
    return bottom - (static_cast<float>(count) * button_step) +
           first_row_margin;
}

constexpr float icon_size = 20.0F;
constexpr float icon_gap = 8.0F;

constexpr std::string_view repository_url =
    "https://github.com/LaffeyNyaa/manotete";
} // namespace

namespace detail {
/// @param height Height in logical pixels.
/// @return Computed value in the units of the surrounding layout.
float menu_page::version_top(float height) {
    return height - menu_column_margin - menu_version_height;
}

void menu_page::enter_settings(core::game &game) {
    game.save_settings();
    game.screens().set_screen(core::screen::Settings);
}

void menu_page::enter_about(core::game &game) {
    game.screens().set_screen(core::screen::About);
}

void menu_page::enter_new_game(core::game &game) { game.lobby_enter_new(); }

void menu_page::enter_join_game(core::game &game) { game.lobby_enter_join(); }

void menu_page::quit_game(core::game &game) { game.app()->stop(); }

void menu_page::enter_character_editor(core::game &game) {
    game.enter_character_list();
}

void menu_page::enter_map_editor(core::game &game) { game.enter_map_list(); }

void menu_page::enter_script_editor(core::game &game) {
    game.script_ui().enter_list();
}

void menu_page::enter_recordings(core::game &game) {
    game.lobby_ui().enter_recording_manager();
    game.screens().set_screen(core::screen::RecordingManager);
}

/// The button column hangs from its bottom edge like before, but a window too
/// short for the whole stack keeps its first row at the viewport top and
/// scrolls the rest below it, instead of burying rows above the frame edge.
/// @param game Game services supplying state, settings and engine handles.
/// @param id Widget identifier carrying pressed state across frames.
/// @param view Read-only view state consulted for this frame.
/// @param rows Row rectangles or documents laid out by the call.
void menu_page::draw_column(core::game &game, engine::ui::widget_id id,
                            const engine::ui::rect &view,
                            std::span<const menu_entry> rows) {
    frame &frame = game.ui()->frame();

    const float bottom = view.bottom();

    const float natural = column_top(bottom, rows.size());

    const float content_height = bottom - natural;

    const float top = std::max(0.0F, natural);

    const float offset =
        frame.scrolling().scroll_area(id, view, content_height);

    const float width =
        engine::ui::widget_detail::scroll_content_width(view, content_height);

    float row_offset = 0.0F;

    for (const menu_entry &entry : rows) {
        const rect box{
            .x = view.x,
            .y = top - offset + row_offset,
            .w = width,
            .h = button_height,
        };

        row_offset += button_step;

        engine::ui::button_style style;
        style.font_size = menu_font;
        style.face_alpha = menu_face_alpha;

        if (frame.buttons().button(widget_key(entry.id), box,
                                   engine::i18n::tr(entry.key), style)) {
            entry.action(game);
        }
    }

    frame.scrolling().scroll_area_end(
        id, view, {.content_height = content_height, .offset = offset}, 1.0F);
}

engine::gpu::texture_id menu_page::repository_icon(core::game &game) {
    if (game.github_icon() != engine::gpu::texture_none ||
        game.gpu() == nullptr) {
        return game.github_icon();
    }

    auto decoded = engine::media::image::decode(
        static_cast<const unsigned char *>(github_webp), github_webp_size);

    if (!decoded.has_value()) {
        return engine::gpu::texture_none;
    }

    engine::media::image icon = std::move(*decoded);
    icon.premultiply_alpha();

    game.github_icon() = game.gpu()->texture_create_rgba8(
        icon.pixels.data(), {.width = icon.width, .height = icon.height});

    return game.github_icon();
}

void menu_page::draw_repository_link(core::game &game, std::string_view version,
                                     const engine::ui::text_style &style) {
    frame &frame = game.ui()->frame();

    const float right =
        static_cast<float>(frame.metrics().dp_width()) - menu_column_margin;

    const float version_top =
        menu_page::version_top(static_cast<float>(frame.metrics().dp_height()));

    const rect box{
        .x = right - frame.surfaces().text().measure(version, style) -
             icon_gap - icon_size,
        .y = version_top + ((menu_version_height - icon_size) * 0.5F),
        .w = icon_size,
        .h = icon_size,
    };

    const engine::ui::widget_id id = widget_key("menu-github");

    engine::ui::widget_state &state = frame.state(id);
    const bool pressed = frame.buttons().pressable(id, box, state, true);

    engine::ui::image_style icon_style;

    icon_style.tint = engine::ui::mix(engine::ui::rgb(0x6F6F7C),
                                      engine::ui::theme::body_text, state.hover)
                          .scaled_alpha(1.0F - (state.press * 0.35F));

    icon_style.cover = false;

    const engine::gpu::texture_id texture = menu_page::repository_icon(game);

    if (texture != engine::gpu::texture_none) {
        frame.surfaces().draw().image(texture, box, icon_style, 1.0F);
    }

    // The constant is literal-backed, so SDL's C string stays terminated.
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
    if (pressed && !SDL_OpenURL(repository_url.data())) {
        engine::core::log_warning(engine::i18n::key::logOpenUrlFailed,
                                  SDL_GetError());
    }
}
} // namespace detail
} // namespace manotete::game::ui
