#ifndef MANOTETE_GAME_CORE_SETTINGS_H
#define MANOTETE_GAME_CORE_SETTINGS_H

#include <cstddef>
#include <string>
#include <vector>

namespace manotete::game::core {
struct lobby_role {
    std::string character_id;
    bool unique = false;
};

/// One saved join target: its canonical `host:port` address and the room name
/// it last reported.
struct lobby_server {
    std::string address;
    std::string name;
};

/// The saved-server list never holds more than this many entries, so a
/// hand-edited settings file cannot grow the join list without limit.
inline constexpr std::size_t lobby_server_limit = 64;

struct settings {
    std::vector<lobby_role> lobby_roles;

    /// The servers the join screen lists, in the order they were added.
    std::vector<lobby_server> lobby_servers;

    std::string nickname;
    std::string language;
    std::string lobby_room_name;
    std::string lobby_admin_password;
    std::string lobby_character_id;
    std::string online_tts_provider;
    std::string online_tts_model;
    std::string online_tts_key;
    std::string online_mt_provider;
    std::string online_mt_model;
    std::string online_mt_key;
    std::string bots_provider;
    std::string bots_model;
    std::string bots_key;

    int display_mode = 1;
    float music_volume = 0.05F;
    float voice_volume = 1.0F;
    int lobby_capacity = 13;
    int lobby_port = 13131;

    bool show_fps = false;
    bool voice_synthesis = false;
    bool voice_translation = false;
    bool lobby_host_roles = false;
    bool online_mt = false;

    /// Computer players: enabled at new game and their online chat model.
    bool bots = false;
};

/// Locale-aware default settings.
settings defaults();

/// Reads and writes the saved options file; callers own the path.
class settings_io {
  public:
    /// Loads settings from the JSON file at `path`; false when the file is
    /// missing or unparsable. Unlisted fields keep their current values, while
    /// empty online providers and models fall back to their defaults.
    static bool load(settings &target, const std::string &path);

    /// Serializes settings as JSON into the file at `path`; false on failure.
    /// The file carries the online provider keys, so it is narrowed to the
    /// owner on POSIX once written.
    static bool save(const settings &source, const std::string &path);

  private:
    /// Narrows a just-written settings file to owner read/write on POSIX, where
    /// the umask otherwise leaves the provider keys readable by every local
    /// user; Windows keeps its inherited ACL. A failure is only logged, since
    /// the settings themselves were saved.
    /// @param path Saved settings file.
    static void restrict_permissions(const std::string &path);
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_SETTINGS_H
