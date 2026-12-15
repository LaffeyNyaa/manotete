#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float list_gap = 16.0F;
constexpr float list_padding = 16.0F;

void draw_loading(frame_state &frame, const page_boxes &boxes) {
    const engine::ui::text_style style = engine::ui::make_text_style(
        18, engine::ui::theme::secondary, engine::ui::text_align::Center);

    const float height = frame.text->line_height(style);

    label(frame,
          {
              .x = boxes.content.x + 24.0F,
              .y = boxes.content.y + 24.0F,
              .w = boxes.content.w - 48.0F,
              .h = height,
          },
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
        return 1.0F;
    }

    const auto [width, height] = game.gpu->texture_size(id);

    if (width <= 0 || height <= 0) {
        return 1.0F;
    }

    return static_cast<float>(width) / static_cast<float>(height);
}

/** Advances the dialogs of a list and reports whether they block the page. */
bool update_modal_fades(core::state &game, frame_state &frame,
                        card_list_state &view) {
    const core::package_modal active = game.package_modal_active;

    view.delete_modal.target = game.delete_confirm_open ? 1.0F : 0.0F;

    view.import_modal.target =
        active == core::package_modal::Import ? 1.0F : 0.0F;

    view.overwrite_modal.target =
        active == core::package_modal::Overwrite ? 1.0F : 0.0F;

    view.message_modal.target =
        active == core::package_modal::Message ? 1.0F : 0.0F;

    advance_fade(frame, view.delete_modal);
    advance_fade(frame, view.import_modal);
    advance_fade(frame, view.overwrite_modal);
    advance_fade(frame, view.message_modal);

    return active != core::package_modal::None ||
           view.delete_modal.current > 0.0F ||
           view.import_modal.current > 0.0F ||
           view.overwrite_modal.current > 0.0F ||
           view.message_modal.current > 0.0F;
}

void update_delete_modal(core::state &game, frame_state &frame,
                         card_list_state &view) {
    if (view.delete_modal.current > 0.0F) {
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

    if (view.import_modal.current > 0.0F) {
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

    if (view.overwrite_modal.current > 0.0F) {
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

    if (view.message_modal.current > 0.0F) {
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

/** One card list's labels, widget ids and callbacks, so the character and map
    pages share one draw path. */
struct card_list_spec {
    core::screen screen = core::screen::CharacterList;
    std::string_view title;
    std::string_view plus_label;
    core::dialog_kind import_kind = core::dialog_kind::None;
    std::string_view import_filter;
    std::string_view import_extension;
    widget_id import_id = 0;
    std::string_view card_family;
    widget_id scroll_id = 0;
    card_grid_style style;
    core::delete_kind delete_kind = core::delete_kind::None;
    void (*collect)(core::state &, std::vector<card_view> &) = nullptr;
    std::size_t (*create)(core::state &) = nullptr;
    void (*open_edit)(core::state &, std::size_t) = nullptr;
};

void collect_character_cards(core::state &game, std::vector<card_view> &cards) {
    const std::vector<data::character> &characters = game.data->characters();

    cards.reserve(characters.size());

    std::ranges::transform(characters, std::back_inserter(cards),
                           [&game](const data::character &entry) {
                               card_view card;
                               card.name = entry.name;
                               card.fit = card_fit::Contain;

                               if (!entry.expressions.empty()) {
                                   card.image = editor::resolve_texture(
                                       game, entry.expressions.front().sprite);

                                   card.image_aspect =
                                       image_aspect(game, card.image);
                               }
                               card.deletable = true;

                               return card;
                           });
}

void collect_map_cards(core::state &game, std::vector<card_view> &cards) {
    const std::vector<data::map> &maps = game.data->maps();

    cards.reserve(maps.size());

    std::ranges::transform(
        maps, std::back_inserter(cards), [&game](const data::map &entry) {
            card_view card;
            card.name = entry.name;
            card.fit = card_fit::Cover;

            card.image = editor::resolve_texture(game, entry.thumbnail);

            card.image_aspect = image_aspect(game, card.image);

            card.deletable = true;

            return card;
        });
}

std::size_t create_character_card(core::state &game) {
    game.data->character_create();
    return game.data->characters().size() - 1;
}

std::size_t create_map_card(core::state &game) {
    game.data->map_create();
    return game.data->maps().size() - 1;
}

void draw_card_list_page(core::state &game, const card_list_spec &spec) {
    if (!game.editor_view) {
        game.editor_view = std::make_unique<card_list_state>();
    }

    card_list_state &view = *game.editor_view;
    frame_state &frame = game.ui->frame();

    const page_boxes boxes =
        page_panel_boxes(frame, {.gap = list_gap, .padding = list_padding});

    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    // Re-requesting the textures every frame costs an absolute path per card;
    // the flag is reset on leaving the list and after a package import.
    bool ready = view.assets_ready;

    if (!ready) {
        ready = screen_assets_ready(game, spec.screen, view.asset_paths,
                                    view.asset_paths_revision);

        view.assets_ready = ready;
    }

    view.assets_fade.target = ready ? 1.0F : 0.0F;
    advance_fade(frame, view.assets_fade);

    std::optional<input_block> guard;

    if (update_modal_fades(game, frame, view)) {
        guard.emplace(frame);
    }

    std::vector<card_view> cards;

    if (ready) {
        spec.collect(game, cards);
    }

    {
        if (page_header(frame, engine::i18n::tr(spec.title))) {
            core::set_screen(game, core::screen::Menu);
        }

        if (draw_header_action(
                frame, spec.import_id,
                engine::i18n::tr(engine::i18n::key::commonImport))) {
            core::open_dialog(game, spec.import_kind, spec.import_filter,
                              spec.import_extension);
        }

        page_panel(frame, boxes.panel);

        if (!ready) {
            draw_loading(frame, boxes);
        } else {
            const card_grid_layout probe = measure_card_grid(
                {.x = 0.0F, .y = 0.0F, .w = boxes.content.w, .h = 0.0F},
                cards.size(), true, spec.style);

            // The scrollbar paints inside the panel's content, so a grid that
            // scrolls is measured again at the gutter-free width: that can only
            // add rows, so the second layout is final.
            const float grid_width =
                engine::ui::widget_detail::scroll_content_width(boxes.scroll,
                                                                probe.height) -
                (list_padding * 2.0F);

            const card_grid_layout layout =
                grid_width < boxes.content.w
                    ? measure_card_grid(
                          {.x = 0.0F, .y = 0.0F, .w = grid_width, .h = 0.0F},
                          cards.size(), true, spec.style)
                    : probe;

            const float offset = engine::ui::scroll_area(
                frame, spec.scroll_id, boxes.scroll, layout.height);

            const rect grid_area{
                .x = boxes.content.x,
                .y = boxes.content.y - offset,
                .w = grid_width,
                .h = layout.height,
            };

            const card_grid_result result =
                draw_card_grid(frame, spec.card_family, grid_area, cards,
                               engine::i18n::tr(spec.plus_label), spec.style,
                               nullptr, view.assets_fade.current);

            if (result.deleted != no_card) {
                game.delete_confirm_open = true;
                game.delete_type = spec.delete_kind;
                game.delete_index = result.deleted;
            }

            if (result.pressed != no_card) {
                spec.open_edit(game, result.pressed);
            }

            if (result.plus_pressed) {
                spec.open_edit(game, spec.create(game));
            }

            engine::ui::scroll_area_end(
                frame, spec.scroll_id, boxes.scroll,
                {.content_height = layout.height, .offset = offset});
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
} // namespace

void draw_character_list(core::state &game) {
    draw_card_list_page(
        game, {
                  .screen = core::screen::CharacterList,
                  .title = engine::i18n::key::menuCharacterEditor,
                  .plus_label = engine::i18n::key::characterNew,
                  .import_kind = core::dialog_kind::CharacterImport,
                  .import_filter = engine::i18n::key::packageFilterCharacter,
                  .import_extension = "manotetecharacter",
                  .import_id = widget_key("char-import"),
                  .card_family = "char-card",
                  .scroll_id = widget_key("char-list-scroll"),
                  .style = {.width = 162.0F, .height = 242.0F, .gap = 12.0F},

                  .delete_kind = core::delete_kind::Character,
                  .collect = collect_character_cards,
                  .create = create_character_card,
                  .open_edit = enter_character_edit,
              });
}

void draw_map_list(core::state &game) {
    draw_card_list_page(
        game, {
                  .screen = core::screen::MapList,
                  .title = engine::i18n::key::menuMapEditor,
                  .plus_label = engine::i18n::key::mapNew,
                  .import_kind = core::dialog_kind::MapImport,
                  .import_filter = engine::i18n::key::packageFilterMap,
                  .import_extension = "manotetemap",
                  .import_id = widget_key("map-import"),
                  .card_family = "map-card",
                  .scroll_id = widget_key("map-list-scroll"),
                  .style = {.width = 162.0F, .height = 162.0F, .gap = 12.0F},

                  .delete_kind = core::delete_kind::Map,
                  .collect = collect_map_cards,
                  .create = create_map_card,
                  .open_edit = enter_map_edit,
              });
}
} // namespace manotete::game::ui
