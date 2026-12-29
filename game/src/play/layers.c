#include "manotete/game/play/layers.h"

#include <stddef.h>

#include "manotete/game/ui/play_view.h"

#define LAYER(idx, layer_kind)                                                 \
    {                                                                          \
        .index = (idx),                                                        \
        .kind = MANO_PLAY_LAYER_##layer_kind,                                  \
    }

const mano_play_layer_rule_t MANO_PLAY_LAYER_RULES[MANO_PLAY_LAYER_RULE_COUNT] =
    {
        LAYER(0U, PANEL),  LAYER(1U, PANEL),  LAYER(2U, PANEL),
        LAYER(3U, PANEL),  LAYER(4U, MODAL),  LAYER(5U, MODAL),
        LAYER(6U, MODAL),  LAYER(7U, MODAL),  LAYER(8U, MODAL),
        LAYER(9U, PANEL),  LAYER(10U, PANEL), LAYER(11U, PANEL),
        LAYER(12U, MODAL), LAYER(13U, MODAL), LAYER(14U, MODAL),
        LAYER(15U, PANEL), LAYER(16U, MENU),  LAYER(17U, MENU),
        LAYER(18U, MENU),  LAYER(19U, MENU),  LAYER(20U, MENU),
        LAYER(21U, MENU),
};

#undef LAYER

bool mano_play_layer_open(const mano_play_view_t *state,
                          const mano_play_layer_rule_t *rule) {
    return state != NULL && rule != NULL &&
           rule->index < MANO_PLAY_VIEW_LAYER_COUNT &&
           mano_play_view_layer_open(state, rule->index);
}

bool mano_play_layer_visible(const mano_play_view_t *state,
                             const mano_play_layer_rule_t *rule) {
    return mano_play_layer_open(state, rule);
}

bool mano_play_any_layer_open(const mano_play_view_t *state) {
    for (size_t i = 0; i < MANO_PLAY_LAYER_RULE_COUNT; ++i) {
        if (mano_play_layer_open(state, &MANO_PLAY_LAYER_RULES[i])) {
            return true;
        }
    }

    return false;
}

bool mano_play_any_layer_open_of_kind(const mano_play_view_t *state,
                                      mano_play_layer_kind_t kind) {
    for (size_t i = 0; i < MANO_PLAY_LAYER_RULE_COUNT; ++i) {
        const mano_play_layer_rule_t *rule = &MANO_PLAY_LAYER_RULES[i];

        if (rule->kind == kind && mano_play_layer_open(state, rule)) {
            return true;
        }
    }

    return false;
}

bool mano_play_any_layer_visible(const mano_play_view_t *state) {
    return mano_play_any_layer_open(state);
}
