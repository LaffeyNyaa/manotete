#include "manotete/game/recording/recording_recovery.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_text.h"

namespace manotete::game::recording::detail {
namespace {
namespace file = engine::platform::file;
namespace keys = engine::i18n::key;
} // namespace

bool recording_recovery::fail_text(std::string &error,
                                   const std::string &detail,
                                   std::string_view fallback_key) {
    error = detail.empty() ? localized(fallback_key) : detail;
    return false;
}

bool recording_recovery::finalize_recording(const std::string &directory,
                                            std::string_view name,
                                            const manifest *partial,
                                            manifest &out, std::string &error) {
    std::vector<event> events;
    std::string journal_error;

    if (!journal_io::read_events(
            file::join({.directory = directory, .name = events_name}), events,
            journal_error)) {
        return fail_text(error, journal_error, keys::recordingErrorCorrupt);
    }

    manifest repaired = partial != nullptr ? *partial : manifest{};

    if (repaired.format_version == 0) {
        repaired.format_version = format_version;
    }

    if (repaired.protocol_version == 0) {
        repaired.protocol_version = static_cast<int>(net::protocol_version);
    }

    repaired.name = std::string(name);
    repaired.recovered = true;

    const std::uint64_t duration = events.empty() ? 0 : events.back().time_ms;

    repaired.duration_ms = duration;

    repaired.end_ms = repaired.start_ms + static_cast<std::int64_t>(duration);

    std::string write_error;

    if (!manifest_io::write_manifest(directory, repaired, write_error)) {
        return fail_text(error, write_error, keys::packageErrorSave);
    }

    if (!file::file_io::write_text(
            file::join({.directory = directory, .name = done_name}),
            std::string_view{})) {
        return fail_text(error, {}, keys::packageErrorSave);
    }

    out = std::move(repaired);
    return true;
}
} // namespace manotete::game::recording::detail
