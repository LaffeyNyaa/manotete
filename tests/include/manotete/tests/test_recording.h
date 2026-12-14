#ifndef MANOTETE_TESTS_TEST_RECORDING_H
#define MANOTETE_TESTS_TEST_RECORDING_H

#include "manotete/game/recording/manifest.h"

namespace manotete::tests {
/** A fully populated manifest at the current format and protocol versions. */
manotete::game::recording::manifest sample_manifest();
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_RECORDING_H
