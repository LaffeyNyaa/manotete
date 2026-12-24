#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/script_list_modals.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct script_list_local {
    static void clamp_selection(core::game &game);
    static void duplicate_script(core::game &game);
    static void open_script(core::game &game);

    static void draw_actions(core::game &game, frame &frame,
                             script_state &state);

    static bool draw_script_row(frame &frame, const widget_id &id,
                                const rect &box, std::string_view text,
                                bool selected);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::text_align;
using engine::ui::widget_detail::scroll_content_width;
namespace theme = engine::ui::theme;

constexpr float panel_gap = 16.0F;
constexpr float actions_gap = 12.0F;
constexpr float actions_height = 34.0F;
constexpr float action_gap = 8.0F;
constexpr float row_height = 34.0F;
constexpr float list_row_gap = 6.0F;
constexpr float panel_padding = 16.0F;
constexpr float empty_line = 30.0F;

bool script_list_local::draw_script_row(frame &frame, const widget_id &id,
                                        const rect &box, std::string_view text,
                                        bool selected) {
    const row_paint paint =
        list_row_helpers::list_row(frame, id, box, {.selected = selected});

    frame.surfaces().text().draw(
        frame.surfaces().draw(), text,
        {.x = box.x + 13.0F, .y = box.y, .w = box.w - 26.0F, .h = box.h},
        engine::ui::make_text_style(theme::body_size,
                                    engine::ui::mix(theme::body_text,
                                                    theme::body_text_hover,
                                                    paint.blend),
                                    text_align::Left, box.h));

    return paint.pressed;
}

void script_list_local::clamp_selection(core::game &game) {
    const std::size_t count = game.data()->scripts().size();

    if (count == 0) {
        game.script_editor().script_index = 0;
        return;
    }

    if (game.script_editor().script_index >= count) {
        game.script_editor().script_index = count - 1;
    }
}

void script_list_local::duplicate_script(core::game &game) {
    auto &scripts = game.data()->scripts();
    const std::size_t index = game.script_editor().script_index;

    if (index >= scripts.size()) {
        return;
    }

    const data::script_document source = scripts.at(index);
    const std::string trimmed = data::name_trim(source.name);

    const std::string base =
        trimmed.empty()
            ? std::string(engine::i18n::tr(engine::i18n::key::scriptNew))
            : trimmed;

    std::string name = data::name_fit(base, 0);

    for (std::size_t suffix = 2;
         !data::script_name_available(*game.data(), name); ++suffix) {
        const std::string tail = " " + std::to_string(suffix);
        name = data::name_fit(base, tail.size()) + tail;
    }

    data::script_document &copy = game.data()->script_create(name);

    copy.map_id = source.map_id;
    copy.scenes = source.scenes;

    std::ignore = game.data()->script_save(copy);
    game.script_editor().script_index = game.data()->scripts().size() - 1;
}

void script_list_local::open_script(core::game &game) {
    const std::size_t index = game.script_editor().script_index;

    if (index < game.data()->scripts().size()) {
        game.script_ui().enter_edit(index);
    }
}

void script_list_local::draw_actions(core::game &game, frame &frame,
                                     script_state &state) {
    const rect area = page_area(frame);
    const float total = actions_height;

    const std::array<std::string_view, 7> labels{
        engine::i18n::tr(engine::i18n::key::commonAdd),
        engine::i18n::tr(engine::i18n::key::commonDelete),
        engine::i18n::tr(engine::i18n::key::scriptActionRename),
        engine::i18n::tr(engine::i18n::key::scriptActionDuplicate),
        engine::i18n::tr(engine::i18n::key::scriptActionImport),
        engine::i18n::tr(engine::i18n::key::scriptActionExport),
        engine::i18n::tr(engine::i18n::key::scriptActionOpen),
    };

    const bool available = !game.data()->scripts().empty();

    const float width =
        (area.w - (action_gap * 6.0F)) / static_cast<float>(labels.size());

    const float top = area.bottom() - total;

    for (std::size_t index = 0; index < labels.size(); ++index) {
        engine::ui::button_style style;
        style.font_size = 18;
        style.primary = index == labels.size() - 1;
        style.disabled = !available && index != 0 && index != 4;

        const rect box{
            .x = area.x + (static_cast<float>(index) * (width + action_gap)),
            .y = top,
            .w = width,
            .h = total,
        };

        if (!frame.buttons().button(widget_key("script-action", index), box,
                                    labels.at(index), style)) {
            continue;
        }

        switch (index) {
        case 0:
            script_list::script_list_modals_helpers::request_create(state);
            break;
        case 1:
            if (available) {
                state.delete_modal.sync(true);
            }

            break;
        case 2:
            game.script_ui().request_rename(state);
            break;
        case 3:
            script_list_local::duplicate_script(game);
            break;
        case 4:
            game.open_dialog(core::dialog_kind::ScriptImport,
                             engine::i18n::key::scriptPackageFilter,
                             "manotetescript");

            break;

        case 5: {
            std::string suggested;

            if (game.script_editor().script_index <
                game.data()->scripts().size()) {
                const data::script_document &entry = game.data()->scripts().at(
                    game.script_editor().script_index);

                suggested = core::package_export_filename(
                    entry.name, entry.id, script::script_package_extension);
            }

            game.open_save_dialog(core::dialog_kind::ScriptExport,
                                  engine::i18n::key::scriptPackageFilter,
                                  "manotetescript", suggested);

            break;
        }
        case 6:
            script_list_local::open_script(game);
            break;
        default:
            break;
        }
    }
}
} // namespace

void ui::script_editor_host::draw_script_list_rows(core::game &game,
                                                   frame &frame,
                                                   const rect &content) {
    auto &scripts = game.data()->scripts();

    if (scripts.empty()) {
        frame.surfaces().text().draw(
            frame.surfaces().draw(),
            engine::i18n::tr(engine::i18n::key::scriptListEmpty),
            {.x = content.x, .y = content.y, .w = content.w, .h = empty_line},
            engine::ui::make_text_style(theme::body_size, theme::secondary,
                                        text_align::Left, empty_line));

        return;
    }

    const float step = row_height + list_row_gap;

    const float content_height =
        (static_cast<float>(scripts.size()) * step) - list_row_gap;

    // The bar draws inside the region it scrolls, so a row card keeps its
    // right edge clear of it and its own name truncates to the same width.
    const float rows_width = scroll_content_width(content, content_height);

    const float offset = frame.scrolling().scroll_area(
        widget_key("script-rows"), content, content_height);

    for (std::size_t index = 0; index < scripts.size(); ++index) {
        const rect row{
            .x = content.x,
            .y = content.y + 1.0F - offset + (static_cast<float>(index) * step),
            .w = rows_width,
            .h = row_height,
        };

        if (row.bottom() < content.y || row.y > content.bottom()) {
            continue;
        }

        const bool selected = index == game.script_editor().script_index;

        if (script_list_local::draw_script_row(
                frame, widget_key("script-row", index), row,
                scripts.at(index).name, selected)) {
            game.script_editor().script_index = index;
        }
    }

    frame.scrolling().scroll_area_end(
        widget_key("script-rows"), content,
        {.content_height = content_height, .offset = offset});
}

void ui::script_editor_host::draw_script_list_modals(core::game &game,
                                                     frame &frame,
                                                     script_state &state) {
    game.script_ui().draw_delete(frame, state,
                                 !frame.focus().blocked() &&
                                     state.delete_modal.target > 0.0F);

    game.script_ui().draw_script_message(
        frame, !frame.focus().blocked() && state.message_modal.target > 0.0F);

    if (state.create_modal.alive()) {
        game.script_ui().draw_create(frame, state, state.create_modal.current,
                                     !frame.focus().blocked() &&
                                         state.create_modal.revealed());
    }

    if (state.rename_modal.alive()) {
        game.script_ui().draw_rename(frame, state, state.rename_modal.current,
                                     !frame.focus().blocked() &&
                                         state.rename_modal.revealed());
    }

    screen_helpers::advance_fade(frame, state.create_modal);
    screen_helpers::advance_fade(frame, state.rename_modal);
}

void ui::script_editor_host::draw_script_list() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    if (game.script_view() == nullptr) {
        game.script_view_slot() = std::make_unique<script_state>();
    }

    script_state &state = *game.script_view();

    const bool modal_open =
        state.delete_modal.alive() || state.message_modal.alive() ||
        state.create_modal.alive() || state.rename_modal.alive();

    if (!modal_open && frame.focus().interactive() &&
        screen_helpers::consume_escape(frame)) {
        (void)game.script_ui().escape();
    }

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    std::optional<input_block> guard;

    if (modal_open) {
        guard.emplace(frame);
    }

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(engine::i18n::key::scriptListTitle),
            true)) {
        (void)game.script_ui().escape();
    }

    rect panel = page_body(frame, panel_gap);
    panel.h -= actions_height + actions_gap;

    frame.surfaces().panel_surface(
        panel, {.face = theme::panel, .line = theme::border});

    draw_script_list_rows(game, frame, panel.inset(panel_padding));
    script_list_local::clamp_selection(game);
    script_list_local::draw_actions(game, frame, state);

    guard.reset();
    draw_script_list_modals(game, frame, state);
}
} // namespace manotete::game::ui
