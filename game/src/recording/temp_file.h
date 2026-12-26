#ifndef MANOTETE_GAME_RECORDING_TEMP_FILE_H
#define MANOTETE_GAME_RECORDING_TEMP_FILE_H

#include <string>

namespace manotete::game::recording::detail {
/// One staged file a scope owns: the path it still holds is its deletion
/// claim, so only the destructor removes the file and only a commit step hands
/// the path over before that.
class temp_file {
  public:
    temp_file() = default;

    /// @param path Staged file this scope owns and deletes on teardown.
    explicit temp_file(std::string path);

    temp_file(const temp_file &) = delete;
    temp_file &operator=(const temp_file &) = delete;
    temp_file(temp_file &&) = delete;
    temp_file &operator=(temp_file &&) = delete;

    /// @throws std::exception when removing the file fails.
    ~temp_file();

    /// @param path Staged file this scope now owns; the previous claim is
    /// dropped without deleting it.
    void set(std::string path);

    /// Keeps the staged file at the path a successful rename moved away.
    void release();

    [[nodiscard]] const std::string &path() const;

  private:
    std::string file_path_;
};
} // namespace manotete::game::recording::detail

#endif // MANOTETE_GAME_RECORDING_TEMP_FILE_H
