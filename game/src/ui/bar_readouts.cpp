#include "manotete/game/ui/bar_readouts.h"

#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
bar_readouts &bar_readouts::instance() {
    static bar_readouts readouts;
    return readouts;
}

const std::string &bar_readouts::text(bool scene_row, std::size_t index,
                                      std::size_t total) {
    label_cache &slot = scene_row ? scene_ : line_;

    std::uint64_t key =
        label_key_text(label_key_seed(), engine::i18n::locale::language());

    key = label_key_value(key, scene_row ? 1U : 0U);
    key = label_key_value(key, index);
    key = label_key_value(key, total);

    if (!slot.matches(key)) {
        const std::string_view label = engine::i18n::tr(
            scene_row ? engine::i18n::key::scriptSceneLabel
                      : engine::i18n::key::scriptDialogueLabel);

        const std::size_t shown = total == 0 ? 0 : index + 1;

        slot.store(key, std::to_string(shown) + "/" + std::to_string(total) +
                            " " + std::string(label));
    }

    return slot.text();
}

const std::string &bar_readouts::readout(const script_state &state,
                                         const data::script_document *script,
                                         const data::script_scene_entry *scene,
                                         bool scene_row) {
    if (scene_row && script == nullptr) {
        static const std::string empty;
        return empty;
    }

    std::size_t index = 0;
    std::size_t total = 0;

    if (scene_row) {
        index = state.scene_index;
        total = script->scenes.size();
    } else {
        index = state.line_index;
        total = scene == nullptr ? 0 : scene->lines.size();
    }

    return instance().text(scene_row, index, total);
}
} // namespace manotete::game::ui::detail
