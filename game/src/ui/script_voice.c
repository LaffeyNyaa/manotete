#include "manotete/game/ui/script_voice.h"

#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_voice_rules.h"

bool mano_script_voice_generatable(const mano_game_t *game,
                                   mano_script_voice_line_target_t target) {
    const mano_script_document_t *script =
        mano_script_voice_active_script(game);

    if (script == NULL || target.scene_index >= script->scenes.count) {
        return false;
    }

    const mano_script_scene_entry_t *scene =
        script->scenes.items + target.scene_index;

    if (target.line_index >= scene->lines.count) {
        return false;
    }

    return mano_script_voice_line_can_generate(game, scene->lines.items +
                                                         target.line_index);
}

bool mano_script_voice_any_generatable(const mano_game_t *game) {
    const mano_script_document_t *script =
        mano_script_voice_active_script(game);

    if (script == NULL) {
        return false;
    }

    for (size_t i = 0; i < script->scenes.count; ++i) {
        const mano_script_scene_entry_t *scene = script->scenes.items + i;

        for (size_t j = 0; j < scene->lines.count; ++j) {
            if (mano_script_voice_line_can_generate(game,
                                                    scene->lines.items + j)) {
                return true;
            }
        }
    }

    return false;
}
