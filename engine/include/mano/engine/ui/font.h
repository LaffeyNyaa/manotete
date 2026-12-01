#pragma once

#include <string>

namespace mano::engine::ui {

/** Discovers a system font file for body text; empty when none is found. */
std::string find_body_path();

/** Discovers a system font file for titles; empty when none is found. */
std::string find_title_path();

/** Discovers a CJK-capable fallback font file; empty when none is found. */
std::string find_fallback_path();

} // namespace mano::engine::ui
