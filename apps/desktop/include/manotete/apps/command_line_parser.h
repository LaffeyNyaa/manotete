#ifndef MANOTETE_APPS_COMMAND_LINE_PARSER_H
#define MANOTETE_APPS_COMMAND_LINE_PARSER_H

#include <memory>
#include <optional>
#include <span>

#include "manotete/apps/command_line.h"

namespace manotete::apps {
/// Interprets the launch arguments, logging each refusal before returning no
/// command line so a mistyped launch exits instead of opening a window.
class command_line_parser {
  public:
    command_line_parser();
    ~command_line_parser();
    command_line_parser(const command_line_parser &) = delete;
    command_line_parser &operator=(const command_line_parser &) = delete;
    command_line_parser(command_line_parser &&) = delete;
    command_line_parser &operator=(command_line_parser &&) = delete;

    /// Parses `argv` starting after the program name; conflicting or unknown
    /// options are logged here.
    /// @param argv Full argument vector including the program name.
    /// @return The launch request, or nullopt when the arguments were refused.
    /// @throws std::bad_alloc when storing an option value allocates.
    [[nodiscard]] std::optional<command_line> parse(std::span<char *> argv);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::apps

#endif // MANOTETE_APPS_COMMAND_LINE_PARSER_H
