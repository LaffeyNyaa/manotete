#include "manotete/game/ui/script_export_option_labels.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <string>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/ui/label_cache.h"
#include "manotete/game/ui/script_export_layout.h"

namespace manotete::game::ui::script_export {
namespace {
namespace key = engine::i18n::key;
} // namespace

script_export_option_labels &script_export_option_labels::instance() {
    static script_export_option_labels cache;
    return cache;
}

const script_export_option_labels::export_option_labels &
script_export_option_labels::labels() {
    script_export_option_labels &cache = instance();

    const std::uint64_t key =
        label_key_text(label_key_seed(), engine::i18n::locale::language());

    if (key == cache.cached.key && !cache.cached.resolutions.empty()) {
        return cache.cached;
    }

    cache.cached.key = key;
    cache.cached.resolutions.clear();
    cache.cached.frame_rates.clear();
    cache.cached.resolutions.reserve(resolution_count);
    cache.cached.frame_rates.reserve(frame_rate_count);

    std::ranges::transform(
        resolutions, std::back_inserter(cache.cached.resolutions),
        [](const std::array<int, 2> &size) {
            return engine::i18n::format(key::videoExportSize, size.at(0),
                                        size.at(1));
        });

    std::ranges::transform(
        frame_rates, std::back_inserter(cache.cached.frame_rates),
        [](const int rate) {
            return engine::i18n::format(key::videoExportFpsLabel, rate);
        });

    return cache.cached;
}
} // namespace manotete::game::ui::script_export
