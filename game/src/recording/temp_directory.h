#ifndef MANOTETE_GAME_RECORDING_TEMP_DIRECTORY_H
#define MANOTETE_GAME_RECORDING_TEMP_DIRECTORY_H

#include <string>

namespace manotete::game::recording::detail {
/// One staged directory a scope owns: the path it still holds is its deletion
/// claim, so only the destructor removes the tree and only a commit step hands
/// the path over before that.
class temp_directory {
  public:
    /// @param path Staged directory this scope owns and removes on teardown.
    explicit temp_directory(std::string path);

    temp_directory(const temp_directory &) = delete;
    temp_directory &operator=(const temp_directory &) = delete;
    temp_directory(temp_directory &&) = delete;
    temp_directory &operator=(temp_directory &&) = delete;

    /// @throws std::exception when removing the tree fails.
    ~temp_directory();

    /// Keeps the staged directory at the path a successful rename moved away.
    void release();

  private:
    std::string dir_path_;
};
} // namespace manotete::game::recording::detail

#endif // MANOTETE_GAME_RECORDING_TEMP_DIRECTORY_H
