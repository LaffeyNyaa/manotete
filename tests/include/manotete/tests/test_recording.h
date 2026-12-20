#ifndef MANOTETE_TESTS_TEST_RECORDING_H
#define MANOTETE_TESTS_TEST_RECORDING_H

#include <string_view>

#include "manotete/game/recording/event.h"
#include "manotete/game/recording/manifest.h"

namespace manotete::tests {
/// A fully populated manifest at the current format and protocol versions.
manotete::game::recording::manifest sample_manifest();

/// Decodes one journal line, failing the calling test when it is invalid.
manotete::game::recording::event decode_event(std::string_view text);
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_RECORDING_H
