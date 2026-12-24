#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/thumbnail_reveal.h"

namespace manotete::game::ui {
namespace {
struct card_list_spec;

struct card_lists_local {
    static void enter_character_edit(core::game &game, std::size_t index);
    static void enter_map_edit(core::game &game, std::size_t index);

    static float image_aspect(core::game &game,
                              engine::gpu::texture_id texture_id);

    static bool update_modal_fades(core::game &game, frame &frame,
                                   card_list_state &view);

    static void update_delete_modal(core::game &game, frame &frame,
                                    card_list_state &view);

    static void update_package_modals(core::game &game, frame &frame,
                                      card_list_state &view);

    static void collect_character_cards(core::game &game,
                                        std::vector<card_view> &cards);

    static void collect_map_cards(core::game &game,
                                  std::vector<card_view> &cards);

    static std::size_t create_character_card(core::game &game);
    static std::size_t create_map_card(core::game &game);

    static void draw_card_list_page(core::game &game,
                                    const card_list_spec &spec);

    static void draw_loading(frame &frame, const page_boxes &boxes);

    static void draw_chrome(core::game &game, frame &frame,
                            const page_boxes &boxes,
                            const card_list_spec &spec);

    static void draw_grid(core::game &game, frame &frame,
                          const page_boxes &boxes, const card_list_spec &spec,
                          const std::vector<card_view> &cards, float reveal);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float list_gap = 16.0F;
constexpr float list_padding = 16.0F;

void card_lists_local::draw_loading(frame &frame, const page_boxes &boxes) {
    const engine::ui::text_style style = engine::ui::make_text_style(
        18, engine::ui::theme::secondary, engine::ui::text_align::Center);

    const float height = frame.surfaces().text().line_height(style);

    screen_helpers::label(frame,
                          {
                              .x = boxes.content.x + 24.0F,
                              .y = boxes.content.y + 24.0F,
                              .w = boxes.content.w - 48.0F,
                              .h = height,
                          },
                          engine::i18n::tr(engine::i18n::key::loadingTitle), 18,
                          engine::ui::theme::secondary,
                          engine::ui::text_align::Center);
}

void card_lists_local::enter_character_edit(core::game &game,
                                            std::size_t index) {
    game.character_editor() = core::character_editor_state{};
    game.character_editor().character_index = index;
    game.screens().set_screen(core::screen::CharacterEdit);
}

void card_lists_local::enter_map_edit(core::game &game, std::size_t index) {
    std::unordered_map<std::string, float> browsed =
        std::move(game.map_editor().floor_memory);

    game.map_editor() = core::map_editor_state{};
    game.map_editor().floor_memory = std::move(browsed);
    game.map_editor().map_index = index;
    game.screens().set_screen(core::screen::MapEdit);
}

float card_lists_local::image_aspect(core::game &game,
                                     engine::gpu::texture_id id) {
    if (id == engine::gpu::texture_none) {
        return 1.0F;
    }

    const auto [width, height] = game.gpu()->texture_size(id);

    if (width <= 0 || height <= 0) {
        return 1.0F;
    }

    return static_cast<float>(width) / static_cast<float>(height);
}

/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param view View state read and updated for this frame.
/// @return True when the operation succeeded; false on refusal or failure.
bool card_lists_local::update_modal_fades(core::game &game, frame &frame,
                                          card_list_state &view) {
    const core::package_modal active = game.packages().active_modal();

    view.delete_modal.sync(game.delete_confirm_open());

    view.import_modal.sync(active == core::package_modal::Import);
    view.overwrite_modal.sync(active == core::package_modal::Overwrite);
    view.message_modal.sync(active == core::package_modal::Message);

    screen_helpers::advance_fade(frame, view.delete_modal);
    screen_helpers::advance_fade(frame, view.import_modal);
    screen_helpers::advance_fade(frame, view.overwrite_modal);
    screen_helpers::advance_fade(frame, view.message_modal);

    return active != core::package_modal::None || view.delete_modal.visible() ||
           view.import_modal.visible() || view.overwrite_modal.visible() ||
           view.message_modal.visible();
}

void card_lists_local::update_delete_modal(core::game &game, frame &frame,
                                           card_list_state &view) {
    if (view.delete_modal.visible()) {
        const card_dialog_action action = cards_helpers::draw_delete_modal(
            frame, view.delete_modal.current, game.delete_confirm_open(),
            game.screens_ui().delete_confirm_text());

        if (action == card_dialog_action::Confirm) {
            game.execute_delete();
            game.delete_confirm_open() = false;
        } else if (action == card_dialog_action::Cancel) {
            game.delete_confirm_open() = false;
        }
    }
}

void card_lists_local::update_package_modals(core::game &game, frame &frame,
                                             card_list_state &view) {
    const core::package_modal active = game.packages().active_modal();

    if (active == core::package_modal::Import) {
        view.import_text = game.packages().message();
    } else if (active == core::package_modal::Overwrite) {
        view.overwrite_text = game.packages().overwrite_text();
    } else if (active == core::package_modal::Message) {
        view.message_text = game.packages().message();
    }

    if (view.import_modal.visible()) {
        const card_dialog_action action = cards_helpers::draw_package_modal(
            frame, view.import_modal.current,
            active == core::package_modal::Import,
            engine::i18n::tr(engine::i18n::key::dialogImportTitle),
            view.import_text, engine::i18n::tr(engine::i18n::key::commonOk),
            false);

        if (action != card_dialog_action::None) {
            game.close_package_modal();
        }
    }

    if (view.overwrite_modal.visible()) {
        const card_dialog_action action = cards_helpers::draw_package_modal(
            frame, view.overwrite_modal.current,
            active == core::package_modal::Overwrite,
            engine::i18n::tr(engine::i18n::key::dialogOverwriteTitle),
            view.overwrite_text,
            engine::i18n::tr(engine::i18n::key::commonImport), true);

        if (action == card_dialog_action::Confirm) {
            game.confirm_package_overwrite();
        } else if (action == card_dialog_action::Cancel) {
            game.close_package_modal();
        }
    }

    if (view.message_modal.visible()) {
        const card_dialog_action action = cards_helpers::draw_message_modal(
            frame, view.message_modal.current,
            active == core::package_modal::Message,
            engine::i18n::tr(engine::i18n::key::dialogImportTitle),
            view.message_text);

        if (action != card_dialog_action::None) {
            game.close_package_modal();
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

/// One card list's labels, widget ids and callbacks, so the character and map
/// pages share one draw path.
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
    void (*collect)(core::game &, std::vector<card_view> &) = nullptr;
    std::size_t (*create)(core::game &) = nullptr;
    void (*open_edit)(core::game &, std::size_t) = nullptr;
};

void card_lists_local::collect_character_cards(core::game &game,
                                               std::vector<card_view> &cards) {
    const std::vector<data::character> &characters = game.data()->characters();

    cards.reserve(characters.size());

    std::ranges::transform(
        characters, std::back_inserter(cards),
        [&game](const data::character &entry) {
            card_view card;
            card.name = entry.name;
            card.fit = card_fit::Contain;

            if (!entry.expressions.empty()) {
                card.image =
                    game.resolve_texture(entry.expressions.front().sprite);

                card.image_aspect =
                    card_lists_local::image_aspect(game, card.image);
            }

            card.deletable = true;

            return card;
        });
}

void card_lists_local::collect_map_cards(core::game &game,
                                         std::vector<card_view> &cards) {
    const std::vector<data::map> &maps = game.data()->maps();

    cards.reserve(maps.size());

    std::ranges::transform(
        maps, std::back_inserter(cards), [&game](const data::map &entry) {
            card_view card;
            card.name = entry.name;
            card.fit = card_fit::Cover;

            card.image = game.resolve_texture(entry.thumbnail);

            card.image_aspect =
                card_lists_local::image_aspect(game, card.image);

            card.deletable = true;

            return card;
        });
}

void card_lists_local::draw_chrome(core::game &game, frame &frame,
                                   const page_boxes &boxes,
                                   const card_list_spec &spec) {
    if (screen_helpers::page_header(frame, engine::i18n::tr(spec.title))) {
        game.screens().set_screen(core::screen::Menu);
    }

    if (screen_helpers::draw_header_action(
            frame, spec.import_id,
            engine::i18n::tr(engine::i18n::key::commonImport))) {
        game.open_dialog(spec.import_kind, spec.import_filter,
                         spec.import_extension);
    }

    screen_helpers::page_panel(frame, boxes.panel);
}

void card_lists_local::draw_grid(core::game &game, frame &frame,
                                 const page_boxes &boxes,
                                 const card_list_spec &spec,
                                 const std::vector<card_view> &cards,
                                 float reveal) {
    const card_grid_layout probe = measure_card_grid(
        {.x = 0.0F, .y = 0.0F, .w = boxes.content.w, .h = 0.0F}, cards.size(),
        true, spec.style);

    // The scrollbar paints inside the panel's content, so a grid that
    // scrolls is measured again at the gutter-free width.
    const float grid_width = engine::ui::widget_detail::scroll_content_width(
                                 boxes.scroll, probe.height) -
                             (list_padding * 2.0F);

    const card_grid_layout layout =
        grid_width < boxes.content.w
            ? measure_card_grid(
                  {.x = 0.0F, .y = 0.0F, .w = grid_width, .h = 0.0F},
                  cards.size(), true, spec.style)
            : probe;

    const float offset = frame.scrolling().scroll_area(
        spec.scroll_id, boxes.scroll, layout.height);

    const rect grid_area{
        .x = boxes.content.x,
        .y = boxes.content.y - offset,
        .w = grid_width,
        .h = layout.height,
    };

    const card_grid_result result = cards_helpers::draw_card_grid(
        frame, spec.card_family, grid_area, cards,
        engine::i18n::tr(spec.plus_label), spec.style, nullptr, reveal);

    if (result.deleted.has_value()) {
        game.delete_confirm_open() = true;
        game.delete_type() = spec.delete_kind;
        game.delete_index() = *result.deleted;
    }

    if (result.pressed.has_value()) {
        spec.open_edit(game, *result.pressed);
    }

    if (result.plus_pressed) {
        spec.open_edit(game, spec.create(game));
    }

    frame.scrolling().scroll_area_end(
        spec.scroll_id, boxes.scroll,
        {.content_height = layout.height, .offset = offset});
}

std::size_t card_lists_local::create_character_card(core::game &game) {
    game.data()->character_create();
    return game.data()->characters().size() - 1;
}

std::size_t card_lists_local::create_map_card(core::game &game) {
    game.data()->map_create();
    return game.data()->maps().size() - 1;
}

void card_lists_local::draw_card_list_page(core::game &game,
                                           const card_list_spec &spec) {
    if (game.editor_view() == nullptr) {
        game.editor_view_slot() = std::make_unique<card_list_state>();
    }

    card_list_state &view = *game.editor_view();
    frame &frame = game.ui()->frame();

    const page_boxes boxes =
        page_panel_boxes(frame, {.gap = list_gap, .padding = list_padding});

    frame.surfaces().draw().fill(frame.metrics().viewport(),
                                 engine::ui::theme::backdrop);

    // Re-requesting the textures every frame costs an absolute path per card;
    // the flag is reset on leaving the list and after a package import.
    bool ready = view.assets_ready;

    if (!ready) {
        ready = game.screens_ui().screen_assets_ready(
            spec.screen, view.asset_paths, view.asset_paths_revision);

        view.assets_ready = ready;
    }

    const float reveal = thumbnail_reveal_helpers::advance_thumbnail_reveal(
        frame, view.assets_fade, ready, false);

    std::optional<input_block> guard;

    if (card_lists_local::update_modal_fades(game, frame, view)) {
        guard.emplace(frame);
    }

    std::vector<card_view> cards;

    if (ready) {
        spec.collect(game, cards);
    }

    {
        draw_chrome(game, frame, boxes, spec);

        if (!ready) {
            card_lists_local::draw_loading(frame, boxes);
        } else {
            draw_grid(game, frame, boxes, spec, cards, reveal);
        }
    }

    guard.reset();
    card_lists_local::update_delete_modal(game, frame, view);
    card_lists_local::update_package_modals(game, frame, view);

    if (view.package_revision_seen != game.packages().revision()) {
        view.package_revision_seen = game.packages().revision();
        view.assets_ready = false;
    }
}
} // namespace

void ui::screen_host::draw_character_list() const {
    core::game &game = owner();

    card_lists_local::draw_card_list_page(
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
                  .collect = card_lists_local::collect_character_cards,
                  .create = card_lists_local::create_character_card,
                  .open_edit = card_lists_local::enter_character_edit,
              });
}

void ui::screen_host::draw_map_list() const {
    core::game &game = owner();

    card_lists_local::draw_card_list_page(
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
                  .collect = card_lists_local::collect_map_cards,
                  .create = card_lists_local::create_map_card,
                  .open_edit = card_lists_local::enter_map_edit,
              });
}
} // namespace manotete::game::ui
