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
#include "manotete/game/core/state.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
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

void draw_summary(frame_state &frame, const net::session &current,
                  const engine::ui::point &at) {
    const std::string players_text =
        format_room_count(static_cast<unsigned>(current.people_count()),
                          static_cast<unsigned>(current.capacity));

    const std::array<std::string_view, 3> values = {
        current.room_name,
        current.map_name,
        players_text,
    };

    const engine::ui::text_style style = summary_style();

    const float right =
        std::min(at.x + 1240.0F, static_cast<float>(frame.dp_width));

    float x = at.x;

    for (const std::string_view &value : values) {
        if (x >= right) {
            break;
        }

        frame.text->draw(*frame.draw, value,
                         {.x = x, .y = at.y, .w = right - x, .h = summary_line},
                         style);

        x += frame.text->measure(value, style) + summary_spacing;
    }
}

/// The colour a role card tints its name with.
engine::ui::color role_tint(const net::playable_role &role) {
    return {
        .r = role.color.at(0),
        .g = role.color.at(1),
        .b = role.color.at(2),
        .a = 255,
    };
}

/// The texture of a role preview, empty until it is uploaded.
image role_image(core::state &game, const net::playable_role &role) {
    image result;

    if (role.preview.empty()) {
        return result;
    }

    result.texture = game.assets->texture(role.preview);

    if (result.texture == engine::gpu::texture_none) {
        return result;
    }

    const std::pair<int, int> size = game.gpu->texture_size(result.texture);
    result.width = size.first;
    result.height = size.second;

    return result;
}

void claim(core::state &game, const net::playable_role &role) {
    if (!net::claim_role(game, role)) {
        return;
    }

    play::reset(game);
    core::set_screen(game, core::screen::Loading);
}

/// The role POD carries no equality of its own and its header is outside this
/// task, so the cache's change test is spelled out here.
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

    const std::vector<net::playable_role> &synced_roles(core::state &game) {
        if (const auto *catalog = catalog_source(game); catalog != nullptr) {
            if (!same_roles(*catalog, cached_roles)) {
                cached_roles = *catalog;
            }

            return cached_roles;
        }

        const net::session *current = game.session.get();

        const std::uint32_t self_owner =
            current != nullptr ? current->self_id : 0;

        const std::size_t count = game.data->characters().size();

        if (current != session || self_owner != owner || count != characters ||
            game.package_revision != revision) {
            session = current;
            owner = self_owner;
            characters = count;
            revision = game.package_revision;
            cached_roles = net::playable_roles(game);
        }

        return cached_roles;
    }

    std::vector<card_view> &
    refresh_cards(core::state &game,
                  const std::vector<net::playable_role> &roles) {
        cards.clear();
        cards.reserve(roles.size());

        for (const net::playable_role &role : roles) {
            const image asset = role_image(game, role);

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
    static const std::vector<net::playable_role> *
    catalog_source(core::state &game) {
        if (game.session != nullptr && game.session->host_characters) {
            return &game.session->role_catalog;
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
} // namespace

void draw_role_select(core::state &game) {
    frame_state &frame = game.ui->frame();
    net::session *current = game.session.get();
    bool leaving = false;

    frame.draw->fill(frame.viewport, theme::backdrop);

    if (current == nullptr) {
        core::set_screen(game, core::screen::Menu);
        return;
    }

    if (current->current_stage != net::stage::Closed) {
        net::enter_room(game);
    }

    if (current->current_stage == net::stage::Playing) {
        play::reset(game);
        core::set_screen(game, core::screen::PlayState);
        leaving = true;
    } else if (current->claim_requested &&
               current->current_stage != net::stage::Preview) {
        core::set_screen(game, core::screen::Loading);
        leaving = true;
    }

    if (leaving) {
        frame.interactive = false;
    }

    if (game.role_view == nullptr) {
        game.role_view = std::make_unique<role_select_state>();
    }

    if (page_header(frame,
                    engine::i18n::tr(engine::i18n::key::roleSelectTitle)) &&
        !leaving) {
        core::set_screen(game, core::screen::Menu);
    }

    if (!leaving && escape_pressed(frame)) {
        core::set_screen(game, core::screen::Menu);
    }

    const rect body = page_area(frame);
    const float summary_top = body.y + header_height + summary_gap;

    draw_summary(frame, *current, {.x = body.x, .y = summary_top});

    const rect scroll{
        .x = body.x,
        .y = summary_top + summary_line + scroll_gap,
        .w = body.w,
        .h = body.bottom() - summary_top - summary_line - scroll_gap -
             observer_button_height - observer_button_gap,
    };

    engine::ui::panel_surface(
        frame, scroll,
        {.face = theme::panel, .line = theme::border, .radius = scroll_radius});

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
    // again at the gutter-free width; fewer columns only add rows, so the
    // second pass is final.
    const float grid_width =
        engine::ui::widget_detail::scroll_content_width(scroll, probe.height) -
        (frame_inset * 2.0F);

    const card_grid_layout layout =
        measure_card_grid({.x = 0.0F, .y = 0.0F, .w = grid_width, .h = 0.0F},
                          roles.size(), false, style);

    const float grid_height = layout.height;

    const rect content{
        .x = scroll.x + frame_inset,
        .y = scroll.y + frame_inset,
        .w = grid_width,
        .h = scroll.h - (frame_inset * 2.0F),
    };

    const engine::ui::widget_id scroll_id = widget_key("role-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, scroll, grid_height);

    std::vector<card_view> &cards =
        role_grid_cache::instance().refresh_cards(game, roles);

    const card_grid_result grid_result =
        draw_card_grid(frame, "role-card",
                       {
                           .x = content.x,
                           .y = content.y - offset,
                           .w = grid_width,
                           .h = grid_height,
                       },
                       cards, "", style);

    if (grid_result.pressed.has_value()) {
        claim(game, roles.at(*grid_result.pressed));
    }

    if (roles.empty()) {
        label(frame,
              {
                  .x = content.x,
                  .y = content.y + static_cast<float>(empty_gap),
                  .w = content.w,
                  .h = summary_line,
              },
              engine::i18n::tr(engine::i18n::key::roleSelectEmpty),
              theme::body_size, theme::secondary, text_align::Center);
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, scroll,
        {.content_height = grid_height, .offset = offset});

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
        engine::ui::button(frame, widget_key("role-observer"), observer_box,
                           observer_label, observer_style) &&
        net::observe_room(game)) {
        play::reset(game);
        core::set_screen(game, core::screen::Loading);
    }
}
} // namespace manotete::game::ui
