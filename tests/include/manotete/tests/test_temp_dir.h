#ifndef MANOTETE_TESTS_TEST_TEMP_DIR_H
#define MANOTETE_TESTS_TEST_TEMP_DIR_H

#include <memory>
#include <string>

namespace manotete::tests {
/**
 * Owns a unique directory under the system temporary path and removes it on
 * destruction, so a failing assertion does not leak the tree.
 */
class temp_dir {
  public:
    temp_dir();
    ~temp_dir();

    temp_dir(const temp_dir &) = delete;
    temp_dir &operator=(const temp_dir &) = delete;
    temp_dir(temp_dir &&) = delete;
    temp_dir &operator=(temp_dir &&) = delete;

    /** The UTF-8 path of the created directory. */
    [[nodiscard]] const std::string &path() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/** Creates a unique directory under the system temporary path. */
std::string make_temp_dir();

/** Removes a directory tree, ignoring errors. */
void remove_temp_dir(const std::string &path);
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_TEMP_DIR_H
