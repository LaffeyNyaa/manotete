#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace manotete::engine::core {

/** One character the host offers from its own room. */
struct lobby_role {
    std::string character_id;
    bool unique = false;
};

/** One saved join target: its canonical `host:port` address and the room name
    it last reported. */
struct lobby_server {
    std::string address;
    std::string name;
};

/** The saved-server list never holds more than this many entries, so a
    hand-edited settings file cannot grow the join list without limit. */
inline constexpr std::size_t lobby_server_limit = 64;

/** Persisted game options. */
struct settings {
    int display_mode = 1;
    float music_volume = 0.05f;
    float voice_volume = 1.0f;
    std::string nickname;
    bool show_fps = false;
    std::string language;
    bool voice_synthesis = false;
    bool voice_translation = false;
    std::string lobby_room_name;
    int lobby_capacity = 13;
    std::string lobby_admin_password;
    int lobby_port = 13131;
    std::string lobby_character_id;
    bool lobby_host_roles = false;
    std::vector<lobby_role> lobby_roles;

    /** The servers the join screen lists, in the order they were added. */
    std::vector<lobby_server> lobby_servers;

    bool online_tts = false;
    bool online_mt = false;
    std::string online_tts_provider;
    std::string online_tts_model;
    std::string online_tts_key;
    std::string online_mt_provider;
    std::string online_mt_model;
    std::string online_mt_key;

    /** Computer players: enabled at new game and their online chat model. */
    bool bots = false;

    std::string bots_provider;
    std::string bots_model;
    std::string bots_key;
};

/** Locale-aware default settings. */
settings defaults();

/** Loads settings from the JSON file at `path`; false when the file is
    missing or unparsable. Unlisted fields keep their current values, while
    empty online providers and models fall back to their defaults. */
bool load(settings &target, const std::string &path);

/** Serializes settings as JSON into the file at `path`; false on failure. */
bool save(const settings &source, const std::string &path);

} // namespace manotete::engine::core
