#include "manotete/game/ui/script_export_detail_text.h"

#include <cstdint>
#include <string>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/ui/label_cache.h"

namespace manotete::game::ui::script_export {
namespace {
namespace key = engine::i18n::key;
} // namespace

script_export_detail_text &script_export_detail_text::instance() {
    static script_export_detail_text cache;
    return cache;
}

const std::string &
script_export_detail_text::text(const video::export_job::settings &chosen) {
    script_export_detail_text &cache = instance();

    std::uint64_t key =
        label_key_text(label_key_seed(), engine::i18n::locale::language());

    key = label_key_value(key, static_cast<std::uint64_t>(chosen.width));
    key = label_key_value(key, static_cast<std::uint64_t>(chosen.height));

    key = label_key_value(key, static_cast<std::uint64_t>(chosen.frame_rate));

    if (!cache.cache.matches(key)) {
        const std::string size = engine::i18n::format(
            key::videoExportSize, chosen.width, chosen.height);

        cache.cache.store(key, engine::i18n::format(key::videoExportInfo, size,
                                                    chosen.frame_rate));
    }

    return cache.cache.text();
}
} // namespace manotete::game::ui::script_export
