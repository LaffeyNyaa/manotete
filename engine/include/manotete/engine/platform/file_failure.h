#pragma once

#include <string>

#include "manotete/engine/platform/file.h"

namespace manotete::engine::platform::file {

/** Records a failure found by a writer that cannot use this module's file
    helpers, such as the ZIP archive writer: logs the localized error and
    queues it for the game's error dialog. */
void record_failure(file_operation operation, const std::string &path,
                    const std::string &detail);

} // namespace manotete::engine::platform::file
