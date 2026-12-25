#ifndef MANOTETE_GAME_CORE_DIALOG_HOST_H
#define MANOTETE_GAME_CORE_DIALOG_HOST_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

namespace manotete::game::core {
class game;

enum class dialog_kind : std::uint8_t {
    None = 0,
    CharacterSprite,
    CharacterVoice,
    CharacterPresetVoice,
    MapThumbnail,
    SceneImage,
    MapMusic,
    ScriptImport,
    ScriptExport,
    MapImport,
    MapExport,
    CharacterImport,
    CharacterExport,
    ScriptVoice,
    VideoExport,
    RecordingImport,
    RecordingExport,
    ItemImage,
};

/// Owns native file dialogs and the shared error dialog mutex.
class dialog_host {
  public:
    /// @throws std::runtime_error when SDL cannot create the dialog lock.
    explicit dialog_host(game &owner);

    ~dialog_host();
    dialog_host(const dialog_host &) = delete;
    dialog_host &operator=(const dialog_host &) = delete;
    dialog_host(dialog_host &&) = delete;
    dialog_host &operator=(dialog_host &&) = delete;

    /// Opens a native open-file dialog, ignoring a second request while one is
    /// already active.
    /// @param kind Job to start once the dialog returns a path.
    /// @param filter_key Localization key of the filter label.
    /// @param pattern File extension pattern passed to SDL.
    /// @throws std::bad_alloc when storing the filter or path allocates.
    void open_dialog(dialog_kind kind, std::string_view filter_key,
                     std::string_view pattern);

    /// Opens a native save-file dialog; `suggested_name` is only used on
    /// Windows, where SDL treats a bare name as an initial file name.
    /// @param kind Job to start once the dialog returns a path.
    /// @param filter_key Localization key of the filter label.
    /// @param pattern File extension pattern passed to SDL.
    /// @param suggested_name Initial file name on Windows.
    /// @throws std::bad_alloc when storing the filter or path allocates.
    void open_save_dialog(dialog_kind kind, std::string_view filter_key,
                          std::string_view pattern,
                          const std::string &suggested_name = {});

    /// Takes the path a finished dialog stored and starts the matching job.
    /// Runs once per frame before the screens draw.
    /// @throws std::bad_alloc when starting the resulting job allocates.
    void process_dialog_result();

    /// @throws std::bad_alloc or std::runtime_error when queueing or showing
    /// the error. Shows the shared error dialog so file and export failures
    /// never stack several overlapping popups.
    /// @param title Localized dialog title.
    /// @param message Error text shown to the player.
    /// @throws std::bad_alloc when queueing the dialog allocates.
    void show_error(std::string title, std::string message);

    /// Pumps asynchronous file-operation failures into the shared error dialog.
    /// @throws std::bad_alloc when queueing a failure allocates.
    void pump_file_failures();

    [[nodiscard]] bool error_open() const;
    void set_error_open(bool value);
    [[nodiscard]] SDL_Mutex *mutex() const;
    [[nodiscard]] dialog_kind active_kind() const;
    void set_active_kind(dialog_kind kind);
    [[nodiscard]] std::string &path();
    [[nodiscard]] std::string &filter_name();
    [[nodiscard]] std::string &filter_pattern();
    [[nodiscard]] SDL_DialogFileFilter &filter();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_DIALOG_HOST_H
