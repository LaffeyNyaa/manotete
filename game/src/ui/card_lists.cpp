#include "mano/game/ui/screens.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/editor/editor.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/screen_assets.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

namespace {

using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_key;

constexpr float list_gap = 16.0f;
constexpr float list_padding = 16.0f;

struct list_boxes {
    rect panel;
    rect scroll;
    rect content;
};

list_boxes list_layout(const frame_state &frame) {
    const rect panel = page_body(frame, list_gap);

    const rect scroll = panel.inset(engine::ui::theme::stroke);

    return {panel,
            scroll,

            {scroll.x + list_padding, scroll.y + list_padding,
             scroll.w - list_padding * 2.0f, scroll.h - list_padding * 2.0f}};
}

void draw_panel(frame_state &frame, const list_boxes &boxes) {
    const engine::ui::corners radius{engine::ui::theme::panel_radius};

    frame.draw->fill_rounded(boxes.panel, engine::ui::theme::panel, radius);

    frame.draw->stroke(boxes.panel, engine::ui::theme::border, radius,
                       engine::ui::theme::stroke);
}

bool draw_header_action(frame_state &frame, engine::ui::widget_id id,
                        std::string_view label) {
    const float width = button_width(frame, label);

    return engine::ui::button(frame, id, header_action_box(frame, width),
                              label);
}

void draw_loading(frame_state &frame, const list_boxes &boxes) {
    const engine::ui::text_style style = engine::ui::make_text_style(
        18, engine::ui::theme::secondary, engine::ui::text_align::Center);

    const float height = frame.text->line_height(style);

    label(frame,

          {boxes.content.x + 24.0f, boxes.content.y + 24.0f,
           boxes.content.w - 48.0f, height},

          engine::i18n::tr(engine::i18n::key::loadingTitle), 18,
          engine::ui::theme::secondary, engine::ui::text_align::Center);
}

void enter_character_edit(core::state &game, std::size_t index) {
    game.character_editor = core::character_editor_state{};
    game.character_editor.character_index = index;
    core::set_screen(game, core::screen::CharacterEdit);
}

void enter_map_edit(core::state &game, std::size_t index) {
    std::unordered_map<std::string, float> browsed =
        std::move(game.map_editor.floor_memory);

    game.map_editor = core::map_editor_state{};
    game.map_editor.floor_memory = std::move(browsed);
    game.map_editor.map_index = index;
    core::set_screen(game, core::screen::MapEdit);
}

float image_aspect(core::state &game, engine::gpu::texture_id id) {
    if (id == engine::gpu::texture_none) {
        return 1.0f;
    }

    const auto [width, height] = game.gpu->texture_size(id);

    if (width <= 0 || height <= 0) {
        return 1.0f;
    }

    return static_cast<float>(width) / static_cast<float>(height);
}

/** Advances the dialogs of a list and reports whether they block the page. */
bool update_modal_fades(core::state &game, frame_state &frame,
                        card_list_state &view) {
    const core::package_modal active = game.package_modal_active;

    view.delete_modal.target = game.delete_confirm_open ? 1.0f : 0.0f;

    view.import_modal.target =
        active == core::package_modal::Import ? 1.0f : 0.0f;

    view.overwrite_modal.target =
        active == core::package_modal::Overwrite ? 1.0f : 0.0f;

    view.message_modal.target =
        active == core::package_modal::Message ? 1.0f : 0.0f;

    advance_fade(frame, view.delete_modal);
    advance_fade(frame, view.import_modal);
    advance_fade(frame, view.overwrite_modal);
    advance_fade(frame, view.message_modal);

    return active != core::package_modal::None ||
           view.delete_modal.current > 0.0f ||
           view.import_modal.current > 0.0f ||
           view.overwrite_modal.current > 0.0f ||
           view.message_modal.current > 0.0f;
}

/** Handles the delete confirmation dialog of the character and map lists. */
void update_delete_modal(core::state &game, frame_state &frame,
                         card_list_state &view) {
    if (view.delete_modal.current > 0.0f) {
        const card_dialog_action action = draw_delete_modal(
            frame, view.delete_modal.current, game.delete_confirm_open,
            delete_confirm_text(game));

        if (action == card_dialog_action::Confirm) {
            editor::execute_delete(game);
            game.delete_confirm_open = false;
        } else if (action == card_dialog_action::Cancel) {
            game.delete_confirm_open = false;
        }
    }
}

/** Handles the import, overwrite and confirmation dialogs of a list. */
void update_package_modals(core::state &game, frame_state &frame,
                           card_list_state &view) {
    const core::package_modal active = game.package_modal_active;

    if (active == core::package_modal::Import) {
        view.import_text = game.package_message;
    } else if (active == core::package_modal::Overwrite) {
        view.overwrite_text = game.package_overwrite_text;
    } else if (active == core::package_modal::Message) {
        view.message_text = game.package_message;
    }

    if (view.import_modal.current > 0.0f) {
        const card_dialog_action action = draw_package_modal(
            frame, view.import_modal.current,
            active == core::package_modal::Import,
            engine::i18n::tr(engine::i18n::key::dialogImportTitle),
            view.import_text, engine::i18n::tr(engine::i18n::key::commonOk),
            false);

        if (action != card_dialog_action::None) {
            core::close_package_modal(game);
        }
    }

    if (view.overwrite_modal.current > 0.0f) {
        const card_dialog_action action = draw_package_modal(
            frame, view.overwrite_modal.current,
            active == core::package_modal::Overwrite,
            engine::i18n::tr(engine::i18n::key::dialogOverwriteTitle),
            view.overwrite_text,
            engine::i18n::tr(engine::i18n::key::commonImport), true);

        if (action == card_dialog_action::Confirm) {
            core::confirm_package_overwrite(game);
        } else if (action == card_dialog_action::Cancel) {
            core::close_package_modal(game);
        }
    }

    if (view.message_modal.current > 0.0f) {
        const card_dialog_action action = draw_message_modal(
            frame, view.message_modal.current,
            active == core::package_modal::Message,
            engine::i18n::tr(engine::i18n::key::dialogImportTitle),
            view.message_text);

        if (action != card_dialog_action::None) {
            core::close_package_modal(game);
        }
    }

    if (dialog_released(view.import_modal)) {
        view.import_text.clear();
    }

    if (dialog_released(view.overwrite_modal)) {
        view.overwrite_text.clear();
    }

    if (dialog_released(view.message_modal)) {
        view.message_text.clear();
    }
}

} // namespace

void draw_character_list(core::state &game) {
    if (!game.editor_view) {
        game.editor_view = std::make_unique<card_list_state>();
    }

    card_list_state &view = *game.editor_view;
    frame_state &frame = game.ui->frame();
    const list_boxes boxes = list_layout(frame);

    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    // Re-requesting the textures every frame costs an absolute path per card;
    // the flag is reset on leaving the list and after a package import.
    bool ready = view.assets_ready;

    if (!ready) {
        ready = screen_assets_ready(game, core::screen::CharacterList);
        view.assets_ready = ready;
    }

    view.assets_fade.target = ready ? 1.0f : 0.0f;
    advance_fade(frame, view.assets_fade);

    std::optional<input_block> guard;

    if (update_modal_fades(game, frame, view)) {
        guard.emplace(frame);
    }

    std::vector<card_view> cards;

    if (ready) {
        cards.reserve(game.data->characters().size());

        for (const data::character &entry : game.data->characters()) {
            card_view card;
            card.name = entry.name;
            card.fit = card_fit::Contain;

            if (!entry.expressions.empty()) {
                card.image = editor::resolve_texture(
                    game, entry.expressions.front().sprite.c_str());

                card.image_aspect = image_aspect(game, card.image);
            }

            card.deletable = true;
            cards.push_back(std::move(card));
        }
    }

    {
        if (page_header(frame, engine::i18n::tr(
                                   engine::i18n::key::menuCharacterEditor))) {
            core::set_screen(game, core::screen::Menu);
        }

        if (draw_header_action(
                frame, widget_key("char-import"),
                engine::i18n::tr(engine::i18n::key::commonImport))) {
            core::open_dialog(game, core::dialog_kind::CharacterImport,
                              engine::i18n::key::packageFilterCharacter,
                              "manocharacter");
        }

        draw_panel(frame, boxes);

        if (!ready) {
            draw_loading(frame, boxes);
        } else {
            constexpr card_grid_style style{162.0f, 242.0f, 12.0f};

            const card_grid_layout layout = measure_card_grid(
                {0.0f, 0.0f, boxes.content.w, 0.0f}, cards.size(), true, style);

            const engine::ui::widget_id scroll_id =
                widget_key("char-list-scroll");

            const float offset = engine::ui::scroll_area(
                frame, scroll_id, boxes.scroll, layout.height);

            const rect grid_area{boxes.content.x, boxes.content.y - offset,
                                 boxes.content.w, layout.height};

            const card_grid_result result = draw_card_grid(
                frame, "char-card", grid_area, cards,
                engine::i18n::tr(engine::i18n::key::characterNew), style,
                nullptr, view.assets_fade.current);

            if (result.deleted != no_card) {
                game.delete_confirm_open = true;
                game.delete_type = core::delete_kind::Character;
                game.delete_index = result.deleted;
            }

            if (result.pressed != no_card) {
                enter_character_edit(game, result.pressed);
            }

            if (result.plus_pressed) {
                game.data->character_create();
                enter_character_edit(game, game.data->characters().size() - 1);
            }

            engine::ui::scroll_area_end(frame, scroll_id, boxes.scroll,
                                        layout.height, offset);
        }
    }

    guard.reset();

    update_delete_modal(game, frame, view);
    update_package_modals(game, frame, view);

    if (view.package_revision_seen != game.package_revision) {
        view.package_revision_seen = game.package_revision;
        view.assets_ready = false;
    }
}

void draw_map_list(core::state &game) {
    if (!game.editor_view) {
        game.editor_view = std::make_unique<card_list_state>();
    }

    card_list_state &view = *game.editor_view;
    frame_state &frame = game.ui->frame();
    const list_boxes boxes = list_layout(frame);

    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    // See draw_character_list: the flag is reset on leaving the list and after
    // a package import.
    bool ready = view.assets_ready;

    if (!ready) {
        ready = screen_assets_ready(game, core::screen::MapList);
        view.assets_ready = ready;
    }

    view.assets_fade.target = ready ? 1.0f : 0.0f;
    advance_fade(frame, view.assets_fade);

    std::optional<input_block> guard;

    if (update_modal_fades(game, frame, view)) {
        guard.emplace(frame);
    }

    std::vector<card_view> cards;

    if (ready) {
        cards.reserve(game.data->maps().size());

        for (const data::map &entry : game.data->maps()) {
            card_view card;
            card.name = entry.name;
            card.fit = card_fit::Cover;
            card.image = editor::resolve_texture(game, entry.thumbnail.c_str());
            card.image_aspect = image_aspect(game, card.image);
            card.deletable = true;
            cards.push_back(std::move(card));
        }
    }

    {
        if (page_header(frame,
                        engine::i18n::tr(engine::i18n::key::menuMapEditor))) {
            core::set_screen(game, core::screen::Menu);
        }

        if (draw_header_action(
                frame, widget_key("map-import"),
                engine::i18n::tr(engine::i18n::key::commonImport))) {
            core::open_dialog(game, core::dialog_kind::MapImport,
                              engine::i18n::key::packageFilterMap, "manomap");
        }

        draw_panel(frame, boxes);

        if (!ready) {
            draw_loading(frame, boxes);
        } else {
            constexpr card_grid_style style{162.0f, 162.0f, 12.0f};

            const card_grid_layout layout = measure_card_grid(
                {0.0f, 0.0f, boxes.content.w, 0.0f}, cards.size(), true, style);

            const engine::ui::widget_id scroll_id =
                widget_key("map-list-scroll");

            const float offset = engine::ui::scroll_area(
                frame, scroll_id, boxes.scroll, layout.height);

            const rect grid_area{boxes.content.x, boxes.content.y - offset,
                                 boxes.content.w, layout.height};

            const card_grid_result result =
                draw_card_grid(frame, "map-card", grid_area, cards,
                               engine::i18n::tr(engine::i18n::key::mapNew),
                               style, nullptr, view.assets_fade.current);

            if (result.deleted != no_card) {
                game.delete_confirm_open = true;
                game.delete_type = core::delete_kind::Map;
                game.delete_index = result.deleted;
            }

            if (result.pressed != no_card) {
                enter_map_edit(game, result.pressed);
            }

            if (result.plus_pressed) {
                game.data->map_create();
                enter_map_edit(game, game.data->maps().size() - 1);
            }

            engine::ui::scroll_area_end(frame, scroll_id, boxes.scroll,
                                        layout.height, offset);
        }
    }

    guard.reset();

    update_delete_modal(game, frame, view);
    update_package_modals(game, frame, view);

    if (view.package_revision_seen != game.package_revision) {
        view.package_revision_seen = game.package_revision;
        view.assets_ready = false;
    }
}

} // namespace mano::game::ui
