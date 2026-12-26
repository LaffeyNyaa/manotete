#include "manotete/game/ui/map_edit_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/map_canvas_draw.h"
#include "manotete/game/ui/map_links.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::map_canvas_draw;
using engine::i18n::tr;
using engine::ui::frame;
using engine::ui::text_align;
using engine::ui::widget_key;
using engine::ui::widget_state;

/// Folds the storey of every scene, so the sorted storey list is rebuilt only
/// when a scene moves to another floor.
/// @param map_data Mutable map entity whose fields and files are updated.
/// @return Computed count or index.
std::uint64_t floor_source_hash(const data::map &map_data) {
    std::uint64_t hash = engine::core::fnv1a(map_data.id);

    for (const data::scene &item : map_data.scenes) {
        const auto floor = static_cast<std::uint32_t>(
            std::lround(item.position.at(1) / data::floor_height));

        hash = engine::core::fnv1a_bytes(&floor, sizeof(floor), {hash});
    }

    return hash;
}

/// The opacity a scene card fades to: ghosts stay dim, off-storey cards hide.
/// @param place Scene card whose opacity and box are derived.
/// @return Computed value in the units of the surrounding layout.
float card_target_alpha(const link_card &place) {
    if (place.ghost) {
        return 0.4F;
    }

    return place.visible ? 1.0F : 0.0F;
}
} // namespace

void ui::editor_host::sync_meta(map_state &view, core::map_editor_state &editor,
                                data::map &map_data) const {
    core::game &game = owner();

    const std::uint64_t meta_hash =
        map_canvas_draw::meta_source_hash(game, map_data);

    if (view.synced_map != editor.map_index || !view.meta_ready ||
        view.meta_hash != meta_hash) {
        view.synced_map = editor.map_index;
        view.meta_ready = true;
        view.meta_hash = meta_hash;
        store_text(view.name, map_data.name);
        view.spawn_open = false;
    }

    const std::uint64_t floor_hash = floor_source_hash(map_data);

    if (view.floor_hash_valid && view.floor_hash == floor_hash &&
        (view.floors.empty() || editor.floor_y.has_value())) {
        return;
    }

    view.floor_hash = floor_hash;
    view.floor_hash_valid = true;
    view.floors = map_data.floors();

    std::optional<float> wanted;

    if (editor.floor_y) {
        wanted = editor.floor_y;
    } else if (const auto stored = editor.floor_memory.find(map_data.id);
               stored != editor.floor_memory.end()) {
        wanted = stored->second;
    }

    const std::optional<std::size_t> shown =
        core::remembered_floor_index(view.floors, wanted);

    if (!shown.has_value()) {
        editor.floor_y = {};
        editor.floor_memory.erase(map_data.id);
        view.floor_open = false;

        return;
    }

    editor.floor_y = view.floors.at(*shown);
}

void map_edit_canvas_helpers::sync_canvas(frame &frame, map_state &view,
                                          const core::map_editor_state &editor,
                                          const data::map &map_data) {
    const float layout_unit = editor::map_scale * editor::zoom_max;
    const float card_width = editor::scene_card_width * editor::zoom_max;
    const float card_height = editor::scene_card_height * editor::zoom_max;
    const float storey = editor.floor_y.value_or(0.0F);

    map_canvas_draw::mark_ghosts(map_data, storey, view.ghosts);
    view.places.resize(map_data.scenes.size());

    for (std::size_t index = 0; index < map_data.scenes.size(); ++index) {
        const data::scene &item = map_data.scenes.at(index);
        link_card &place = view.places.at(index);

        place.x = item.position.at(0) * layout_unit;
        place.y = -item.position.at(2) * layout_unit;
        place.width = card_width;
        place.height = card_height;
        place.ghost = view.ghosts.at(index);

        place.visible = place.ghost || same_floor(item.position.at(1), storey);
    }

    const std::vector<link_request> links =
        link_requests(map_data, storey, view.places);

    const std::vector<link_segment> segments =
        build_segments(route_links(view.places, links));

    view.cards.resize(view.places.size());

    for (std::size_t index = 0; index < view.places.size(); ++index) {
        map_state::card_fade &card = view.cards.at(index);

        card.place = view.places.at(index);

        card.value.target = card_target_alpha(card.place);

        screen_helpers::advance_fade(frame, card.value);
    }

    map_canvas_draw::sync_lines(frame, view, segments);
}

void ui::editor_host::draw_canvas_body(
    frame &frame, map_state &view, data::map &map_data,
    const map_layout &layout, const canvas_camera &camera, bool assets_ready,
    std::optional<std::size_t> hovered, bool card_pressed) const {
    core::game &game = owner();

    frame.surfaces().panel_surface(
        layout.canvas,
        {.face = canvas_face, .line = engine::ui::theme::border});

    frame.surfaces().draw().push_clip(layout.canvas_inner);

    if (assets_ready && camera.opacity > 0.0F) {
        map_canvas_draw::draw_links(frame, view, camera);

        for (std::size_t index = 0;
             index < view.cards.size() && index < map_data.scenes.size();
             ++index) {
            const bool active_card = hovered.has_value() && *hovered == index;

            widget_state &interaction =
                frame.state(widget_key("map-scene-card", index));

            frame.approach(interaction.hover,
                           engine::ui::glide{
                               .target = active_card ? 1.0F : 0.0F,
                               .speed = 8.0F,
                           });

            frame.approach(
                interaction.press,
                engine::ui::glide{
                    .target = card_pressed && active_card ? 1.0F : 0.0F,
                    .speed = engine::ui::card_press_speed,
                });

            const float opacity =
                view.cards.at(index).value.current * camera.opacity;

            if (opacity <= 0.0F) {
                continue;
            }

            map_canvas_draw::draw_scene_card(
                game, frame, map_data.scenes.at(index),
                view.cards.at(index).place, camera, opacity, interaction);
        }
    }

    frame.surfaces().draw().pop_clip();

    if (!assets_ready || !view.canvas_fade.settled()) {
        const float alpha = 1.0F - view.canvas_fade.current;

        frame.surfaces().draw().fill(layout.canvas_inner,
                                     canvas_face.scaled_alpha(alpha));

        screen_helpers::label(frame, layout.canvas_inner,
                              tr(engine::i18n::key::loadingTitle),
                              engine::ui::theme::body_size,
                              engine::ui::theme::secondary.scaled_alpha(alpha),
                              text_align::Center);
    }
}
} // namespace manotete::game::ui
