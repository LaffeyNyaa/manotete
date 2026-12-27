#include "manotete/game/ui/script_list_page.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/script_list_modals.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::text_align;
namespace theme = engine::ui::theme;
} // namespace

bool script_list_page::draw_script_row(frame &frame, const widget_id &id,
                                       const rect &box, std::string_view text,
                                       bool selected) {
    const row_paint paint =
        list_row_helpers::list_row(frame, id, box, {.selected = selected});

    frame.surfaces().text().draw(
        frame.surfaces().draw(), text,
        {
            .x = box.x + script_list_page::script_list_row_text_padding,
            .y = box.y,
            .w =
                box.w - (script_list_page::script_list_row_text_padding * 2.0F),
            .h = box.h,
        },
        engine::ui::make_text_style(theme::body_size,
                                    engine::ui::mix(theme::body_text,
                                                    theme::body_text_hover,
                                                    paint.blend),
                                    text_align::Left, box.h));

    return paint.pressed;
}

void script_list_page::clamp_selection(core::game &game) {
    const std::size_t count = game.data()->scripts().size();

    if (count == 0) {
        game.script_editor().script_index = 0;
        return;
    }

    if (game.script_editor().script_index >= count) {
        game.script_editor().script_index = count - 1;
    }
}

void script_list_page::duplicate_script(core::game &game) {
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

void script_list_page::open_script(core::game &game) {
    const std::size_t index = game.script_editor().script_index;

    if (index < game.data()->scripts().size()) {
        game.script_ui().enter_edit(index);
    }
}

void script_list_page::draw_actions(core::game &game, frame &frame,
                                    script_state &state) {
    const rect area = page_area(frame);
    const float total = script_list_page::script_list_actions_height;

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
        (area.w - (script_list_page::script_list_action_gap * 6.0F)) /
        static_cast<float>(labels.size());

    const float top = area.bottom() - total;

    for (std::size_t index = 0; index < labels.size(); ++index) {
        engine::ui::button_style style;
        style.font_size = 18;
        style.primary = index == labels.size() - 1;
        style.disabled = !available && index != 0 && index != 4;

        const rect box{
            .x = area.x + (static_cast<float>(index) *
                           (width + script_list_page::script_list_action_gap)),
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
            script_list_page::duplicate_script(game);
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
            script_list_page::open_script(game);
            break;
        default:
            break;
        }
    }
}
} // namespace manotete::game::ui
