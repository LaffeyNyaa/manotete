#ifndef MANOTETE_APPS_APPLICATION_H
#define MANOTETE_APPS_APPLICATION_H

#include <memory>
#include <span>

namespace manotete::apps {
/// Owns the whole launch sequence so startup, console setup, dispatch and
/// shutdown stay in one place regardless of the selected run mode.
class application {
  public:
    application();
    ~application();
    application(const application &) = delete;
    application &operator=(const application &) = delete;
    application(application &&) = delete;
    application &operator=(application &&) = delete;

    /// Runs the launch described by `argv`, logging and converting any
    /// exception into a process exit code.
    /// @param argv Argument vector including the program name.
    /// @return One of `exit_code`.
    int run(std::span<char *> argv);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::apps

#endif // MANOTETE_APPS_APPLICATION_H
