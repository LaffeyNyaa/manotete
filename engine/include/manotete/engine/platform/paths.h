#ifndef MANOTETE_ENGINE_PLATFORM_PATHS_H
#define MANOTETE_ENGINE_PLATFORM_PATHS_H

#include <memory>
#include <string>
#include <string_view>

namespace manotete::engine::platform {
/** The per-user writable directory; empty when the platform cannot provide
    one. Nothing is created, so callers still have to make their own
    subdirectories. */
std::string pref_directory();

/** Locates the asset directory and the per-user writable directory. */
class paths {
  public:
    /** Throws std::runtime_error when the writable directory cannot be set up.
     */
    paths();

    ~paths();
    paths(const paths &) = delete;
    paths &operator=(const paths &) = delete;
    paths(paths &&) = delete;
    paths &operator=(paths &&) = delete;

    /** Writable directory for saves, settings and caches. */
    [[nodiscard]] const std::string &user() const;

    /** Read-only directory holding game assets. */
    [[nodiscard]] const std::string &assets() const;

    /** Joins a relative path onto the writable directory. */
    [[nodiscard]] std::string user_join(std::string_view path) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_PATHS_H
