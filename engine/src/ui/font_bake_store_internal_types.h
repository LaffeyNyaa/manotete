#ifndef MANOTETE_ENGINE_UI_FONT_BAKE_STORE_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_UI_FONT_BAKE_STORE_INTERNAL_TYPES_H

#include <cstdint>
#include <string>
#include <unordered_map>

#include "manotete/engine/ui/text_rasterizer.h"

namespace manotete::engine::ui::detail {
/// One prune pass: the cache directory to clean and the file the save just
/// wrote, which must survive it. Bundled so the two can never be swapped.
struct prune_request {
    std::string directory;
    std::string keep;
};

/// One cache file the prune may remove, with the touch time that decides
/// whether it survives. Bundled so the sort key cannot drift from its name.
struct stale_file {
    std::string name;
    std::int64_t modified = 0;
};

/// The four values one bake save carries; heap-allocated so the worker's task
/// copy of the job can never throw.
struct bake_save_job {
    std::unordered_map<std::uint64_t, baked_glyph> entries;
    std::string path;
    std::string directory;
    std::uint64_t fingerprint = 0;
};
} // namespace manotete::engine::ui::detail

#endif // MANOTETE_ENGINE_UI_FONT_BAKE_STORE_INTERNAL_TYPES_H
