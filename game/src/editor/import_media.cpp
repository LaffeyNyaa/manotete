#include <atomic>
#include <exception>
#include <format>
#include <random>
#include <string>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/editor/import_conversion.h"
#include "manotete/game/editor/import_internal.h"

namespace manotete::game::editor {
std::string random_music_id() {
    std::random_device device;
    std::string id;
    id.reserve(16);

    for (int byte = 0; byte < 8; ++byte) {
        id += std::format("{:02x}", device() & 0xFFU);
    }

    return id;
}

void import_job::run_import_job() {
    try {
        detail::import_conversion::run(*this);
    } catch (const std::exception &) {
        ok = false;
        failure = engine::i18n::key::errImportFailed;
    }

    finished.store(true, std::memory_order_release);
}
} // namespace manotete::game::editor
