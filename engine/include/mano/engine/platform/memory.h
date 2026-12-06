#pragma once

#include <cstddef>
#include <optional>

namespace mano::engine::platform {

/** This process's resident memory in bytes, or nullopt when the platform
    cannot report it; diagnostics only. */
std::optional<std::size_t> resident_bytes();

/** The largest resident size this process has reached, in bytes. */
std::optional<std::size_t> peak_resident_bytes();

} // namespace mano::engine::platform
