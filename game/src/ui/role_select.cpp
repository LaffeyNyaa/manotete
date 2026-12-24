#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct role_select_boxes;

struct role_select_local {
    static image role_image(core::game &game, const net::playable_role &role);
    static void claim(core::game &game, const net::playable_role &role);

    static void draw_summary(frame &frame, const net::session &current,
                             const engine::ui::point &at);

    static void draw_role_grid(core::game &game, frame &frame,
                               const role_select_boxes &boxes);

    static void draw_observer_button(core::game &game, frame &frame,
                                     const role_select_boxes &boxes,
                                     bool leaving);

    static void draw_role_select_cards(core::game &game, frame &frame,
                                       const role_select_boxes &boxes,
                                       bool leaving);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;

namespace theme = engine::ui::theme;

constexpr float summary_gap = 14.0F;
constexpr float summary_line = 26.0F;
constexpr float summary_spacing = 24.0F;
constexpr float scroll_gap = 16.0F;
constexpr float scroll_padding = 16.0F;
constexpr float scroll_radius = 12.0F;
constexpr float card_width = 160.0F;
constexpr float card_height = 240.0F;
constexpr float card_margin = 12.0F;
constexpr int empty_gap = 24;
constexpr float observer_button_height = 46.0F;
constexpr float observer_button_gap = 12.0F;

engine::ui::text_style summary_style() {
    return engine::ui::make_text_style(theme::body_size, theme::secondary,
                                       engine::ui::text_align::Left,
                                       summary_line);
}

void role_select_local::draw_summary(frame &frame, const net::session &current,
                                     const engine::ui::point &at) {
    const std::string players_text =
        format_room_count(static_cast<unsigned>(current.room().people_count()),
                          static_cast<unsigned>(current.room().capacity));

    const std::array<std::string_view, 3> values = {
        current.room().room_name,
        current.room().map_name,
        players_text,
    };

    const engine::ui::text_style style = summary_style();

    const float right = std::min(
        at.x + 1240.0F, static_cast<float>(frame.metrics().dp_width()));

    float x = at.x;

    for (const std::string_view &value : values) {
        if (x >= right) {
            break;
        }

        frame.surfaces().text().draw(
            frame.surfaces().draw(), value,
            {.x = x, .y = at.y, .w = right - x, .h = summary_line}, style);

        x += frame.surfaces().text().measure(value, style) + summary_spacing;
    }
}

/// @param role Role whose colour and permissions are resolved.
engine::ui::color role_tint(const net::playable_role &role) {
    return {
        .r = role.color.at(0),
        .g = role.color.at(1),
        .b = role.color.at(2),
        .a = 255,
    };
}

/// The texture of a role preview, empty until it is uploaded.
/// @param game Game services supplying state, settings and engine handles.
/// @param role Role whose colour and permissions are resolved.
/// @throws std::bad_alloc when allocating, formatting or logging.
image role_select_local::role_image(core::game &game,
                                    const net::playable_role &role) {
    image result;

    if (role.preview.empty()) {
        return result;
    }

    result.texture = game.assets()->texture(role.preview);

    if (result.texture == engine::gpu::texture_none) {
        return result;
    }

    const std::pair<int, int> size = game.gpu()->texture_size(result.texture);
    result.width = size.first;
    result.height = size.second;

    return result;
}

void role_select_local::claim(core::game &game,
                              const net::playable_role &role) {
    if (!game.claim_role(role)) {
        return;
    }

    game.reset_play();
    game.screens().set_screen(core::screen::Loading);
}

/// The role POD carries no equality of its own and its header is outside this
/// task, so the cache's change test is spelled out here.
/// @param left Left edge in logical pixels.
/// @param right Right edge in logical pixels.
/// @return True when same role holds; false otherwise.
bool same_role(const net::playable_role &left,
               const net::playable_role &right) {
    return left.id == right.id && left.name == right.name &&
           left.color == right.color && left.preview == right.preview &&
           left.preview_hash == right.preview_hash &&
           left.local_index == right.local_index &&
           left.resource_owner == right.resource_owner &&
           left.has_local == right.has_local &&
           left.has_preview_hash == right.has_preview_hash &&
           left.unique == right.unique && left.taken == right.taken;
}

bool same_roles(const std::vector<net::playable_role> &left,
                const std::vector<net::playable_role> &right) {
    return left.size() == right.size() &&
           std::equal(left.begin(), left.end(), right.begin(), same_role);
}

/// The catalog behind the grid changes only when a room event rewrites it, so
/// the frame re-verifies a cached copy instead of rebuilding it, and the card
/// descriptors live in storage the grid reuses.
struct role_grid_cache {
    static role_grid_cache &instance() {
        static role_grid_cache cache;
        return cache;
    }

    const std::vector<net::playable_role> &synced_roles(core::game &game) {
        if (const auto *catalog = catalog_source(game); catalog != nullptr) {
            if (!same_roles(*catalog, cached_roles)) {
                cached_roles = *catalog;
            }

            return cached_roles;
        }

        const net::session *current = game.session();

        const std::uint32_t self_owner =
            current != nullptr ? current->room().self_id : 0;

        const std::size_t count = game.data()->characters().size();

        if (current != session || self_owner != owner || count != characters ||
            game.packages().revision() != revision) {
            session = current;
            owner = self_owner;
            characters = count;
            revision = game.packages().revision();
            cached_roles = game.playable_roles();
        }

        return cached_roles;
    }

    std::vector<card_view> &
    refresh_cards(core::game &game,
                  const std::vector<net::playable_role> &roles) {
        cards.clear();
        cards.reserve(roles.size());

        for (const net::playable_role &role : roles) {
            const image asset = role_select_local::role_image(game, role);

            card_view card;

            card.name = role.name;
            card.image = asset.texture;
            card.image_aspect = asset.aspect();
            card.fit = card_fit::Contain;
            card.name_tint = role_tint(role);
            card.disabled = role.taken;

            cards.push_back(card);
        }

        return cards;
    }

    /// A host client keeps the authoritative catalog on the session, where the
    /// UI can read it without the by-value rebuild.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return Borrowed result, or nullptr when none is available.
    static const std::vector<net::playable_role> *
    catalog_source(core::game &game) {
        if (game.session() != nullptr &&
            game.session()->context().host_characters) {
            return &game.session()->context().role_catalog;
        }

        return nullptr;
    }

    const net::session *session = nullptr;
    std::uint32_t owner = 0;
    std::size_t characters = 0;
    std::size_t revision = 0;
    std::vector<net::playable_role> cached_roles;
    std::vector<card_view> cards;
};

/// The outer page box and the inner scroll viewport of the role picker.
struct role_select_boxes {
    rect scroll;
    rect body;
};

void role_select_local::draw_role_grid(core::game &game, frame &frame,
                                       const role_select_boxes &boxes) {
    const rect &scroll = boxes.scroll;
    const float frame_inset = theme::stroke + scroll_padding;

    const std::vector<net::playable_role> &roles =
        role_grid_cache::instance().synced_roles(game);

    const float full_width = scroll.w - (frame_inset * 2.0F);

    const card_grid_style style{
        .width = card_width + (theme::stroke * 2.0F),
        .height = card_height + (theme::stroke * 2.0F),
        .gap = card_margin,
    };

    const card_grid_layout probe =
        measure_card_grid({.x = 0.0F, .y = 0.0F, .w = full_width, .h = 0.0F},
                          roles.size(), false, style);

    // The scrollbar paints inside the panel, so a grid that scrolls is measured
    // again at the gutter-free width.
    const float grid_width =
        engine::ui::widget_detail::scroll_content_width(scroll, probe.height) -
        (frame_inset * 2.0F);

    const card_grid_layout layout =
        measure_card_grid({.x = 0.0F, .y = 0.0F, .w = grid_width, .h = 0.0F},
                          roles.size(), false, style);

    const rect content{
        .x = scroll.x + frame_inset,
        .y = scroll.y + frame_inset,
        .w = grid_width,
        .h = scroll.h - (frame_inset * 2.0F),
    };

    const engine::ui::widget_id scroll_id = widget_key("role-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, scroll, layout.height);

    std::vector<card_view> &cards =
        role_grid_cache::instance().refresh_cards(game, roles);

    const card_grid_result grid_result =
        cards_helpers::draw_card_grid(frame, "role-card",
                                      {
                                          .x = content.x,
                                          .y = content.y - offset,
                                          .w = grid_width,
                                          .h = layout.height,
                                      },
                                      cards, "", style);

    if (grid_result.pressed.has_value()) {
        claim(game, roles.at(*grid_result.pressed));
    }

    if (roles.empty()) {
        screen_helpers::label(
            frame,
            {
                .x = content.x,
                .y = content.y + static_cast<float>(empty_gap),
                .w = content.w,
                .h = summary_line,
            },
            engine::i18n::tr(engine::i18n::key::roleSelectEmpty),
            theme::body_size, theme::secondary, text_align::Center);
    }

    frame.scrolling().scroll_area_end(
        scroll_id, scroll, {.content_height = layout.height, .offset = offset});
}

void role_select_local::draw_observer_button(core::game &game, frame &frame,
                                             const role_select_boxes &boxes,
                                             bool leaving) {
    const rect &body = boxes.body;

    const std::string_view observer_label =
        engine::i18n::tr(engine::i18n::key::roleSelectObserver);

    const float observer_width =
        std::max(260.0F, button_width(frame, observer_label,
                                      {.size = theme::body_size}));

    const rect observer_box{
        .x = body.right() - observer_width,
        .y = body.bottom() - observer_button_height,
        .w = observer_width,
        .h = observer_button_height,
    };

    engine::ui::button_style observer_style;
    observer_style.font_size = theme::body_size;

    if (!leaving &&
        frame.buttons().button(widget_key("role-observer"), observer_box,
                               observer_label, observer_style) &&
        game.observe_room()) {
        game.reset_play();
        game.screens().set_screen(core::screen::Loading);
    }
}

void role_select_local::draw_role_select_cards(core::game &game, frame &frame,
                                               const role_select_boxes &boxes,
                                               bool leaving) {
    draw_role_grid(game, frame, boxes);
    draw_observer_button(game, frame, boxes, leaving);
}
} // namespace

void ui::lobby_host::draw_role_select() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();
    net::session *current = game.session();
    bool leaving = false;

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    if (current == nullptr) {
        game.screens().set_screen(core::screen::Menu);
        return;
    }

    if (current->context().current_stage != net::stage::Closed) {
        game.enter_room();
    }

    if (current->context().current_stage == net::stage::Playing) {
        game.reset_play();
        game.screens().set_screen(core::screen::PlayState);
        leaving = true;
    } else if (current->context().claim_requested &&
               current->context().current_stage != net::stage::Preview) {
        game.screens().set_screen(core::screen::Loading);
        leaving = true;
    }

    if (leaving) {
        frame.focus().set_interactive(false);
    }

    if (game.role_view() == nullptr) {
        game.role_view_slot() = std::make_unique<role_select_state>();
    }

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(engine::i18n::key::roleSelectTitle)) &&
        !leaving) {
        game.screens().set_screen(core::screen::Menu);
    }

    if (!leaving && escape_pressed(frame)) {
        game.screens().set_screen(core::screen::Menu);
    }

    const rect body = page_area(frame);
    const float summary_top = body.y + header_height + summary_gap;

    role_select_local::draw_summary(frame, *current,
                                    {.x = body.x, .y = summary_top});

    const rect scroll{
        .x = body.x,
        .y = summary_top + summary_line + scroll_gap,
        .w = body.w,
        .h = body.bottom() - summary_top - summary_line - scroll_gap -
             observer_button_height - observer_button_gap,
    };

    frame.surfaces().panel_surface(
        scroll,
        {.face = theme::panel, .line = theme::border, .radius = scroll_radius});

    role_select_local::draw_role_select_cards(
        game, frame, {.scroll = scroll, .body = body}, leaving);
}
} // namespace manotete::game::ui
