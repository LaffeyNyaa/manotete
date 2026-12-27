#ifndef MANOTETE_GAME_EDITOR_IMPORT_FLOW_H
#define MANOTETE_GAME_EDITOR_IMPORT_FLOW_H

#include <string>
#include <string_view>

#include "manotete/game/editor/editor.h"

namespace manotete::game::editor {
/// Runs the editor's file-dialog imports: it resolves where a picked file
/// lands, hands the conversion to a worker and applies the finished result to
/// the data the job belongs to.
class import_flow {
  public:
    /// @param owner Game whose editors, tasks and store the import uses.
    explicit import_flow(core::game *owner);

    /// Queues the import of one picked file; nothing happens while another
    /// import runs or when the kind is refused.
    /// @param kind Category discriminator selecting destination and owner.
    /// @param path Game-form path using forward slashes.
    /// @throws std::bad_alloc when creating the job allocates.
    void start(core::dialog_kind kind, std::string_view path);

    /// Applies a finished import on the main thread.
    /// @throws std::bad_alloc when applying the result allocates.
    void poll();

  private:
    /// What a finished job applies to: the data the conversion belongs to, plus
    /// the flags that decide which parts of it the commit has to save.
    struct import_owner {
        data::character *character_data = nullptr;
        data::map *map_data = nullptr;
        data::script_document *script_data = nullptr;
        std::string *relative = nullptr;
        std::string_view category;
        std::string_view id;
        bool save_character = false;
        bool save_map = false;
        bool save_script = false;
        bool forget = false;
        bool music = false;
        bool preset_voice = false;
    };

    /// Where a picked file lands: the directory, the fixed name or generated
    /// stem the kind calls for, and the prefix a random name starts with.
    /// `name` may view `generated_name`; the spec lives only through target
    /// resolution, so the view never outlives the string it points into.
    struct import_target_spec {
        std::string directory;
        std::string generated_name;
        std::string_view name;
        std::string_view prefix;
    };

    /// One file-dialog import kind: how a picked file resolves to a
    /// destination, and which data its finished job belongs to.
    struct import_kind_entry {
        core::dialog_kind kind;

        bool (import_flow::*resolve_target)(import_job &, std::string_view,
                                            import_target_spec &) const;

        bool (import_flow::*resolve_owner)(import_job &, import_owner &) const;
    };

    void show_import_error(std::string_view reason) const;

    static std::string import_target(const std::string &directory,
                                     std::string_view name,
                                     const file_name_parts &parts);

    static const import_kind_entry *entry_for(core::dialog_kind kind);

    /// Resolves the sprite-expression owner: a job still matches only while its
    /// character and the expression modal are the ones it was queued for.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_sprite(import_job &job, import_owner &out) const;

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_voice(import_job &job, import_owner &out) const;

    /// Resolves the preset-voice owner; a stale job has already written its
    /// file under the generated name, so it is removed rather than orphaned.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::exception when a file or directory operation fails.
    bool owner_for_preset_voice(import_job &job, import_owner &out) const;

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_thumbnail(import_job &job, import_owner &out) const;

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_scene_image(import_job &job, import_owner &out) const;

    /// Resolves the script-line owner: every index the job carries must still
    /// address a line of the script it was queued for.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_script_voice(import_job &job, import_owner &out) const;

    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool owner_for_music(import_job &job, import_owner &out) const;

    /// Writes the converted file's reference into the data it belongs to,
    /// choosing the field by what the job turned out to be.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    void apply_import_result(import_job &job, import_owner &out) const;

    /// Persists only the data the applied reference belongs to, so an import
    /// never rewrites an unrelated library.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    void save_import_owner(import_job &job, const import_owner &out) const;

    /// Resolves the data a job belongs to, refusing one whose editor left the
    /// slot it was queued for; a refused job drops its converted file where the
    /// file was already written.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param out Caller-owned result filled on success.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool resolve_import_owner(import_job &job, import_owner &out);

    void apply_import(import_job &job);

    bool target_for_sprite(import_job &job, std::string_view path,
                           import_target_spec &spec) const;

    bool target_for_voice(import_job &job, std::string_view path,
                          import_target_spec &spec) const;

    bool target_for_preset_voice(import_job &job, std::string_view path,
                                 import_target_spec &spec) const;

    bool target_for_script_voice(import_job &job, std::string_view path,
                                 import_target_spec &spec) const;

    bool target_for_thumbnail(import_job &job, std::string_view path,
                              import_target_spec &spec) const;

    bool target_for_scene_image(import_job &job, std::string_view path,
                                import_target_spec &spec) const;

    bool target_for_music(import_job &job, std::string_view path,
                          import_target_spec &spec) const;

    bool apply_target(const import_kind_entry &entry, import_job &job,
                      std::string_view path, import_target_spec &spec);

    /// Resolves the destination of a picked file, refusing a kind this window
    /// does not import from a file dialog.
    /// @param job In-flight job whose stage and error state are advanced.
    /// @param kind Category discriminator selecting the handled case.
    /// @param path Game-form path using forward slashes.
    /// @param spec Borrowed import_target_spec supplied by the caller.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool resolve_import_target(import_job &job, core::dialog_kind kind,
                               std::string_view path, import_target_spec &spec);

    core::game *owner_;
};
} // namespace manotete::game::editor

#endif // MANOTETE_GAME_EDITOR_IMPORT_FLOW_H
