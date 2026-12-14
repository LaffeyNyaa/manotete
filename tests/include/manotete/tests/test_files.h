#ifndef MANOTETE_TESTS_TEST_FILES_H
#define MANOTETE_TESTS_TEST_FILES_H

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::tests {
/** Creates every missing parent directory of `path`. */
void ensure_parent(const std::string &path);

/** Writes UTF-8 text to `path`, creating missing parent directories first. */
void write_file(const std::string &path, std::string_view text);

/** Writes binary contents to `path`, creating missing parent directories
    first. */
void write_binary(const std::string &path,
                  const std::vector<std::uint8_t> &bytes);

/** Copies `text` into the byte vector the archive helpers expect. */
std::vector<std::uint8_t> to_bytes(std::string_view text);
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_FILES_H
