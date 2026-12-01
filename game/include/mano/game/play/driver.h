#pragma once

#include <cstdint>
#include <string_view>

namespace mano::game::play {

/** The actions the play screen asks from whatever currently drives it: a live
    network session or a recording playback. Keeping these behind one interface
    is what lets both feed the same screen. */
class driver {
  public:
    virtual ~driver() = default;

    /** The local player watches without playing a character. */
    virtual bool observer_mode() const = 0;

    virtual bool can_speak() const = 0;
    virtual std::uint32_t cooldown_remaining(std::uint64_t now_ms) const = 0;

    virtual void submit_chat(std::string_view text) = 0;
    virtual void submit_move(int scene) = 0;
    virtual void submit_stand(std::uint32_t target) = 0;
    virtual void submit_expression(std::uint32_t index) = 0;

    /** Moves the observer's listener to the scene of one room presence. */
    virtual void submit_teleport(std::uint32_t target) = 0;

    /** Whether the driver supports the server panel's admin controls. */
    virtual bool admin_available() const = 0;

    virtual void submit_admin_login(std::string_view password) = 0;
    virtual void submit_kick(std::uint32_t target) = 0;
};

} // namespace mano::game::play
