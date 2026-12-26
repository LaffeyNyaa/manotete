#ifndef MANOTETE_TESTS_SCOPED_ENV_H
#define MANOTETE_TESTS_SCOPED_ENV_H

#include <optional>
#include <string>
#include <string_view>

namespace manotete::tests {
/// Sets or clears one environment variable for a scope and restores whatever
/// the process held before, so no case leaks its key into another.
class scoped_env {
  public:
    scoped_env(std::string_view key, std::optional<std::string_view> value);
    ~scoped_env();

    scoped_env(const scoped_env &) = delete;
    scoped_env &operator=(const scoped_env &) = delete;
    scoped_env(scoped_env &&) = delete;
    scoped_env &operator=(scoped_env &&) = delete;

  private:
    std::string name_;
    std::optional<std::string> previous_;
};
} // namespace manotete::tests

#endif // MANOTETE_TESTS_SCOPED_ENV_H
