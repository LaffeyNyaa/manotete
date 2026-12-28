#ifndef MANOTETE_TESTS_TEST_TEMP_DIR_H
#define MANOTETE_TESTS_TEST_TEMP_DIR_H

#include <memory>
#include <string>

namespace manotete::tests {
/// Owns a unique directory under the system temporary path and removes it on
/// destruction, so a failing assertion does not leak the tree.
class temp_dir {
  public:
    temp_dir();
    ~temp_dir();

    temp_dir(const temp_dir &) = delete;
    temp_dir &operator=(const temp_dir &) = delete;
    temp_dir(temp_dir &&) = delete;
    temp_dir &operator=(temp_dir &&) = delete;

    /// The UTF-8 path of the created directory.
    [[nodiscard]] const std::string &path() const;

    /// Creates a unique directory under the system temporary path.
    /// @throws std::system_error or std::runtime_error when creation fails.
    static std::string create_unique();

    /// Removes a directory tree, ignoring errors.
    static void remove(const std::string &path);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_TEMP_DIR_H
