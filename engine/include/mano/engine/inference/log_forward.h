#pragma once

#include <cstdint>

#include "mano/inference/api.h"

namespace mano::engine::inference {

/** Turns one diagnostic record from the inference module into a localized log
    line at the matching severity. */
void forward_log(mano_log_level level, mano_log_stage stage, std::int64_t first,
                 std::int64_t second, std::int64_t third, const char *text);

} // namespace mano::engine::inference
