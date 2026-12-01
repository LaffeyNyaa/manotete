#pragma once

#include <string>

namespace mano::tests {

/** Creates a unique directory under the system temporary path. */
std::string make_temp_dir();

/** Removes a directory tree, ignoring errors. */
void remove_temp_dir(const std::string &path);

} // namespace mano::tests
