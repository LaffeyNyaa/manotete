#include "mano/game/ui/screens.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/naming.h"
#include "mano/game/data/rename.h"
#include "mano/game/data/script.h"
#include "mano/game/script/package.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/script_flow.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

namespace {

using engine::ui::corners;
using engine::ui::text_align;
namespace theme = engine::ui::theme;

constexpr float panel_gap = 16.0f;
constexpr float actions_gap = 12.0f;
constexpr float actions_height = 34.0f;
constexpr float action_gap = 8.0f;
constexpr float row_height = 34.0f;
constexpr float list_row_gap = 6.0f;
constexpr float panel_padding = 16.0f;
constexpr float empty_line = 30.0f;
constexpr float dialog_width = 460.0f;
constexpr float dialog_error_height = 22.0f;
constexpr float dialog_footer_height = 40.0f;
constexpr float dialog_field_gap = 10.0f;
constexpr float dialog_footer_gap = 16.0f;

engine::ui::text_style make_style(int size, const engine::ui::color &tint,
                                  text_align align, float line_height = 0.0f) {
    engine::ui::text_style style;
    style.size = size;
    style.face = engine::ui::font_face::Body;
    style.tint = tint;
    style.align = align;

    if (line_height > 0.0f) {
        style.line_height = line_height;
    }

    return style;
}

/** The localized message for a key; its `%s` takes `name` when present. */
std::string localized_message(std::string_view key,
                              const std::string &name = {}) {
    std::string text(engine::i18n::tr(key));

    if (name.empty()) {
        return text;
    }

    const std::size_t placeholder = text.find("%s");

    if (placeholder != std::string::npos) {
        text.replace(placeholder, 2, name);
    }

    return text;
}

bool list_row(frame_state &frame, const widget_id &id, const rect &box,
              std::string_view text, bool selected) {
    engine::ui::widget_state &state = frame.state(id);
    const bool pressed = engine::ui::pressable(frame, id, box, state, true);

    engine::ui::color face = theme::control;

    if (selected) {
        face = engine::ui::rgb(0x2A2A33);
    } else {
        face =
            engine::ui::mix(theme::control, theme::control_hover, state.hover);
    }

    face = engine::ui::mix(face, theme::control_press, state.press);

    const engine::ui::color line =
        selected
            ? theme::accent
            : engine::ui::mix(theme::border, theme::border_hover, state.hover);

    frame.draw->fill_rounded(box, face, corners{theme::control_radius});
    frame.draw->stroke(box, line, corners{theme::control_radius},
                       theme::stroke);

    frame.text->draw(*frame.draw, text,
                     {box.x + 13.0f, box.y, box.w - 26.0f, box.h},

                     make_style(18, theme::body_text, text_align::Left, box.h));

    return pressed;
}

void clamp_selection(core::state &game) {
    const std::size_t count = game.data->scripts().size();

    if (count == 0) {
        game.script_editor.script_index = 0;

        return;
    }

    if (game.script_editor.script_index >= count) {
        game.script_editor.script_index = count - 1;
    }
}

void request_create(script_state &state) {
    state.create_name.fill('\0');
    state.create_map_index = 0;
    state.create_map_open = false;
    state.create_error.clear();
    state.create_focus = true;
    state.create_modal.target = 1.0f;
}

void confirm_create(core::state &game, script_state &state) {
    const std::vector<data::map> &maps = game.data->maps();

    if (maps.empty() || state.create_map_index < 0 ||
        static_cast<std::size_t>(state.create_map_index) >= maps.size()) {
        return;
    }

    const std::string name = data::script_name_trim(
        buffer_text(state.create_name.data(), state.create_name.size()));

    if (name.empty()) {
        state.create_error = localized_message(engine::i18n::key::errNameEmpty);

        return;
    }

    if (!data::name_usable(name)) {
        state.create_error =
            localized_message(engine::i18n::key::errNameInvalid, name);

        return;
    }

    if (!data::script_name_available(*game.data, name)) {
        state.create_error =
            localized_message(engine::i18n::key::scriptErrorNameTaken);

        return;
    }

    data::script_document &created = game.data->script_create(name);

    const data::map &bound =
        maps[static_cast<std::size_t>(state.create_map_index)];

    created.map_id = bound.id;

    const int scene = created.scene_add(data::script_scene_name(created),
                                        bound.scenes.empty() ? -1 : 0);

    if (scene >= 0) {
        created.line_add(static_cast<std::size_t>(scene), std::string{});
    }

    game.data->script_save(created);
    game.script_editor.script_index = game.data->scripts().size() - 1;
    state.create_modal.target = 0.0f;
    state.create_map_open = false;
}

void duplicate_script(core::state &game) {
    auto &scripts = game.data->scripts();
    const std::size_t index = game.script_editor.script_index;

    if (index >= scripts.size()) {
        return;
    }

    const data::script_document source = scripts[index];
    const std::string trimmed = data::script_name_trim(source.name);

    const std::string base =
        trimmed.empty()
            ? std::string(engine::i18n::tr(engine::i18n::key::scriptNew))
            : trimmed;

    std::string name = data::name_fit(base, 0);

    for (std::size_t suffix = 2; !data::script_name_available(*game.data, name);
         ++suffix) {
        const std::string tail = " " + std::to_string(suffix);
        name = data::name_fit(base, tail.size()) + tail;
    }

    data::script_document &copy = game.data->script_create(name);

    copy.map_id = source.map_id;
    copy.scenes = source.scenes;

    game.data->script_save(copy);
    game.script_editor.script_index = game.data->scripts().size() - 1;
}

void open_script(core::state &game) {
    const std::size_t index = game.script_editor.script_index;

    if (index < game.data->scripts().size()) {
        script_flow::enter_edit(game, index);
    }
}

void request_rename(core::state &game, script_state &state) {
    const std::size_t index = game.script_editor.script_index;
    auto &scripts = game.data->scripts();

    if (index >= scripts.size()) {
        return;
    }

    state.rename_index = index;
    state.rename_error.clear();
    state.rename_focus = true;

    store_text(state.rename_name.data(), state.rename_name.size(),
               scripts[index].name);

    state.rename_modal.target = 1.0f;
}

void confirm_rename(core::state &game, script_state &state) {
    if (state.rename_index >= game.data->scripts().size()) {
        state.rename_modal.target = 0.0f;

        return;
    }

    const std::string name = data::script_name_trim(
        buffer_text(state.rename_name.data(), state.rename_name.size()));

    const std::string_view failure =
        data::script_rename(*game.data, state.rename_index, name);

    if (!failure.empty()) {
        state.rename_error = localized_message(failure, name);

        return;
    }

    game.script_editor.script_index = state.rename_index;
    state.rename_modal.target = 0.0f;
}

float name_dialog_height(bool has_error, bool has_map_row) {
    const float error_block =
        has_error ? dialog_error_height + dialog_field_gap : 0.0f;

    const float rows = engine::ui::row_height * (has_map_row ? 2.0f : 1.0f);

    const float row_spacing = row_gap * (has_map_row ? 2.0f : 1.0f);

    return dialog_content_top + row_spacing + rows + error_block +
           dialog_footer_gap + dialog_footer_height + dialog_padding +
           theme::stroke;
}

void draw_name_error(frame_state &frame, std::string_view error, float left,
                     float top, float width, float opacity) {
    if (error.empty()) {
        return;
    }

    frame.text->draw(*frame.draw, error,
                     {left, top, width, dialog_error_height},

                     make_style(16, theme::error.scaled_alpha(opacity),
                                text_align::Left, dialog_error_height));
}

void draw_create_modal(core::state &game, frame_state &frame,
                       script_state &state, float opacity, bool interactive) {
    const std::vector<data::map> &maps = game.data->maps();

    const std::string error =
        maps.empty() ? localized_message(engine::i18n::key::hintCreateMapFirst)
                     : state.create_error;

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);
    const bool ready = interactive && alpha >= 1.0f;

    const float height = name_dialog_height(!error.empty(), true);

    const rect box{(static_cast<float>(frame.dp_width) - dialog_width) * 0.5f,
                   (static_cast<float>(frame.dp_height) - height) * 0.5f,
                   dialog_width, height};

    engine::ui::modal_backdrop(frame, alpha);

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::scriptCreateTitle),
        alpha);

    const float name_top = content.y + row_gap;
    const row_boxes name_row = split_row(content, name_top);

    field_label(frame, name_row.label,
                engine::i18n::tr(engine::i18n::key::scriptNameLabel), alpha);

    const widget_id name_id = widget_key("script-create-input");

    if (state.create_focus && ready) {
        frame.focus_id = name_id;
        state.create_focus = false;
    }

    const engine::ui::text_input_result result =
        text_field(frame, name_id, name_row.control, state.create_name,
                   state.create_name.size() - 1, alpha);

    if (result.changed) {
        state.create_error.clear();
    }

    const float map_top = name_row.control.bottom() + row_gap;
    const row_boxes map_row = split_row(content, map_top);

    field_label(frame, map_row.label,
                engine::i18n::tr(engine::i18n::key::scriptMapLabel), alpha);

    std::vector<std::string> options;

    if (maps.empty()) {
        options.emplace_back(engine::i18n::tr(engine::i18n::key::scriptNoMap));
    } else {
        for (const data::map &map_data : maps) {
            options.push_back(map_data.name);
        }
    }

    dropdown_state map_dropdown{state.create_map_open, state.create_map_index};
    panel_block covered(frame);

    covered.cover(map_dropdown.open, map_row.control, options.size());

    dropdown_field(
        frame, widget_key("script-create-map"), map_row.control, options,
        map_dropdown, [&state](int picked) { state.create_map_index = picked; },

        !maps.empty(), alpha);

    state.create_map_open = map_dropdown.open;
    state.create_map_index = map_dropdown.selected;

    draw_name_error(frame, error, content.x,
                    map_row.control.bottom() + dialog_field_gap, content.w,
                    alpha);

    const rect footer{content.x, content.bottom() - dialog_footer_height,
                      content.w, dialog_footer_height};

    dialog_action action = dialog_footer(
        frame, footer, engine::i18n::tr(engine::i18n::key::commonOk),
        engine::i18n::tr(engine::i18n::key::commonCancel), true, !maps.empty(),
        alpha, widget_key("map-dialog-confirm"),
        widget_key("map-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (!maps.empty() && result.submitted) {
        action = dialog_action::Confirm;
    }

    if (state.create_map_open && escape_pressed(frame)) {
        state.create_map_open = false;
    } else if (action == dialog_action::Cancel || escape_pressed(frame)) {
        state.create_modal.target = 0.0f;
        state.create_map_open = false;
    } else if (action == dialog_action::Confirm) {
        confirm_create(game, state);
    }
}

void draw_rename_modal(core::state &game, frame_state &frame,
                       script_state &state, float opacity, bool interactive) {
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);
    const bool ready = interactive && alpha >= 1.0f;

    const float height = name_dialog_height(!state.rename_error.empty(), false);

    const rect box{(static_cast<float>(frame.dp_width) - dialog_width) * 0.5f,
                   (static_cast<float>(frame.dp_height) - height) * 0.5f,
                   dialog_width, height};

    engine::ui::modal_backdrop(frame, alpha);

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::scriptRenameTitle),
        alpha);

    const row_boxes name_row = split_row(content, content.y + row_gap);

    field_label(frame, name_row.label,
                engine::i18n::tr(engine::i18n::key::scriptNameLabel), alpha);

    const widget_id name_id = widget_key("script-rename-input");

    if (state.rename_focus && ready) {
        frame.focus_id = name_id;
        state.rename_focus = false;
    }

    const engine::ui::text_input_result result =
        text_field(frame, name_id, name_row.control, state.rename_name,
                   state.rename_name.size() - 1, alpha);

    if (result.changed) {
        state.rename_error.clear();
    }

    draw_name_error(frame, state.rename_error, content.x,
                    name_row.control.bottom() + dialog_field_gap, content.w,
                    alpha);

    const rect footer{content.x, content.bottom() - dialog_footer_height,
                      content.w, dialog_footer_height};

    dialog_action action = dialog_footer(
        frame, footer, engine::i18n::tr(engine::i18n::key::commonOk),
        engine::i18n::tr(engine::i18n::key::commonCancel), true, true, alpha,
        widget_key("script-dialog-confirm"),
        widget_key("script-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (result.submitted) {
        action = dialog_action::Confirm;
    }

    if (action == dialog_action::Cancel || escape_pressed(frame)) {
        state.rename_modal.target = 0.0f;
    } else if (action == dialog_action::Confirm) {
        confirm_rename(game, state);
    }
}

void draw_actions(core::state &game, frame_state &frame, script_state &state) {
    const rect area = page_area(frame);
    const float total = actions_height;

    const std::array<std::string_view, 7> labels{
        engine::i18n::tr(engine::i18n::key::commonAdd),
        engine::i18n::tr(engine::i18n::key::commonDelete),
        engine::i18n::tr(engine::i18n::key::scriptActionRename),
        engine::i18n::tr(engine::i18n::key::scriptActionDuplicate),
        engine::i18n::tr(engine::i18n::key::scriptActionImport),
        engine::i18n::tr(engine::i18n::key::scriptActionExport),
        engine::i18n::tr(engine::i18n::key::scriptActionOpen)};

    const bool available = !game.data->scripts().empty();

    const float width =
        (area.w - action_gap * 6.0f) / static_cast<float>(labels.size());

    const float top = area.bottom() - total;

    for (std::size_t index = 0; index < labels.size(); ++index) {
        engine::ui::button_style style;
        style.font_size = 18;
        style.primary = index == labels.size() - 1;
        style.disabled = !available && index != 0 && index != 4;

        const rect box{area.x +
                           static_cast<float>(index) * (width + action_gap),
                       top, width, total};

        if (!engine::ui::button(frame, widget_key("script-action", index), box,
                                labels[index], style)) {
            continue;
        }

        switch (index) {
        case 0:
            request_create(state);
            break;
        case 1:
            if (available) {
                state.delete_modal.target = 1.0f;
            }

            break;
        case 2:
            request_rename(game, state);
            break;
        case 3:
            duplicate_script(game);
            break;
        case 4:
            core::open_dialog(game, core::dialog_kind::ScriptImport,
                              engine::i18n::key::scriptPackageFilter,
                              "manoscript");

            break;

        case 5: {
            std::string suggested;

            if (game.script_editor.script_index < game.data->scripts().size()) {
                const data::script_document &entry =
                    game.data->scripts()[game.script_editor.script_index];

                suggested = core::package_export_filename(
                    entry.name, entry.id, script::script_package_extension);
            }

            core::open_save_dialog(game, core::dialog_kind::ScriptExport,
                                   engine::i18n::key::scriptPackageFilter,
                                   "manoscript", suggested);

            break;
        }
        case 6:
            open_script(game);
            break;
        default:
            break;
        }
    }
}

} // namespace

void draw_script_list(core::state &game) {
    frame_state &frame = game.ui->frame();

    if (game.script_view == nullptr) {
        game.script_view = std::make_unique<script_state>();
    }

    script_state &state = *game.script_view;
    const rect area = page_area(frame);

    const bool modal_open =
        state.delete_modal.target > 0.0f || state.delete_modal.current > 0.0f ||
        state.message_modal.target > 0.0f ||
        state.message_modal.current > 0.0f ||
        state.create_modal.target > 0.0f || state.create_modal.current > 0.0f ||
        state.rename_modal.target > 0.0f || state.rename_modal.current > 0.0f;

    if (!modal_open && frame.interactive && consume_escape(frame)) {
        script_flow::escape(game);
    }

    frame.draw->fill(frame.viewport, theme::backdrop);

    const bool saved_interactive = frame.interactive;

    if (modal_open) {
        frame.interactive = false;
    }

    if (page_header(frame, engine::i18n::tr(engine::i18n::key::scriptListTitle),
                    true)) {
        script_flow::escape(game);
    }

    const rect panel{area.x, area.y + header_height + panel_gap, area.w,
                     area.h - header_height - panel_gap - actions_height -
                         actions_gap};

    frame.draw->fill_rounded(panel, theme::panel, corners{theme::panel_radius});
    frame.draw->stroke(panel, theme::border, corners{theme::panel_radius},
                       theme::stroke);

    const rect content = panel.inset(panel_padding);
    auto &scripts = game.data->scripts();

    if (scripts.empty()) {
        frame.text->draw(
            *frame.draw, engine::i18n::tr(engine::i18n::key::scriptListEmpty),
            {content.x, content.y, content.w, empty_line},

            make_style(18, theme::secondary, text_align::Left, empty_line));
    } else {
        const float step = row_height + list_row_gap;

        const float content_height =
            static_cast<float>(scripts.size()) * step - list_row_gap;

        const float offset = engine::ui::scroll_area(
            frame, widget_key("script-rows"), content, content_height);

        for (std::size_t index = 0; index < scripts.size(); ++index) {
            const rect row{content.x,
                           content.y + 1.0f - offset +
                               static_cast<float>(index) * step,
                           content.w, row_height};

            if (row.bottom() < content.y || row.y > content.bottom()) {
                continue;
            }

            const bool selected = index == game.script_editor.script_index;

            if (list_row(frame, widget_key("script-row", index), row,
                         scripts[index].name, selected)) {
                game.script_editor.script_index = index;
            }
        }

        engine::ui::scroll_area_end(frame, widget_key("script-rows"), content,
                                    content_height, offset);
    }

    const std::size_t count = scripts.size();

    if (state.delete_modal.target > 0.0f && count > 0 &&
        game.script_editor.script_index >= count) {
        game.script_editor.script_index = count - 1;
    }

    clamp_selection(game);

    draw_actions(game, frame, state);
    frame.interactive = saved_interactive;

    if (!state.message.empty() && message_modal_closed(state.message_modal)) {
        state.message_modal.target = 1.0f;
    }

    if (state.delete_modal.current > 0.0f) {
        const card_dialog_action action = draw_package_modal(
            frame, state.delete_modal.current,
            !frame.blocked && state.delete_modal.target > 0.0f,
            engine::i18n::tr(engine::i18n::key::scriptDeleteTitle),
            engine::i18n::tr(engine::i18n::key::scriptDeleteConfirm),
            engine::i18n::tr(engine::i18n::key::commonDelete), true);

        if (action == card_dialog_action::Confirm) {
            if (game.script_editor.script_index < game.data->scripts().size()) {
                game.data->script_delete(game.script_editor.script_index);
                clamp_selection(game);
            }

            state.delete_modal.target = 0.0f;
        } else if (action == card_dialog_action::Cancel) {
            state.delete_modal.target = 0.0f;
        }
    }

    if (state.message_modal.target > 0.0f ||
        state.message_modal.current > 0.0f) {
        const card_dialog_action action = draw_message_modal(
            frame, state.message_modal.current,
            !frame.blocked && state.message_modal.target > 0.0f,
            engine::i18n::tr(engine::i18n::key::scriptEditorTitle),
            state.message);

        if (action != card_dialog_action::None) {
            state.message_modal.target = 0.0f;
        }
    }

    if (state.create_modal.target > 0.0f || state.create_modal.current > 0.0f) {
        draw_create_modal(game, frame, state, state.create_modal.current,
                          !frame.blocked && state.create_modal.target > 0.0f &&
                              state.create_modal.current >= 1.0f);
    }

    if (state.rename_modal.target > 0.0f || state.rename_modal.current > 0.0f) {
        draw_rename_modal(game, frame, state, state.rename_modal.current,
                          !frame.blocked && state.rename_modal.target > 0.0f &&
                              state.rename_modal.current >= 1.0f);
    }

    advance_fade(frame, state.message_modal);

    if (message_modal_closed(state.message_modal)) {
        state.message.clear();
    }

    advance_fade(frame, state.delete_modal);
    advance_fade(frame, state.create_modal);
    advance_fade(frame, state.rename_modal);
}

} // namespace mano::game::ui
