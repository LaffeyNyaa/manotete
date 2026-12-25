#ifndef MANOTETE_GAME_NET_SESSION_ITEMS_H
#define MANOTETE_GAME_NET_SESSION_ITEMS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/item/item.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
class session;

/// Internal component of a live session, implemented in one translation unit.
/// It owns the client side of the room's item system: the committed list and
/// the two-phase pending draft, the server's action outcomes and events, and
/// the sync confirmation every joined client sends once a draft's images have
/// arrived here.
class session_items {
  public:
    explicit session_items(session &owner);
    ~session_items();
    session_items(const session_items &) = delete;
    session_items &operator=(const session_items &) = delete;
    session_items(session_items &&) = delete;
    session_items &operator=(session_items &&) = delete;

    /// Applies one committed or pending item list packet.
    /// @throws std::bad_alloc when decoding or storing the list allocates.
    void apply_list(const void *data, std::size_t size);

    /// Drops one item the server deleted.
    void apply_delete(const message_item_delete &remove);

    /// Records the outcome of one admin or action request for the item screen.
    /// @throws std::bad_alloc when storing the localized key allocates.
    void apply_result(const message_item_result &result);

    /// Turns one authoritative action outcome into the room's system line and,
    /// when it carries one, the temporary item card.
    /// @throws std::bad_alloc when formatting or allocating text fails.
    void apply_event(const message_item_event &event);

    /// Asks the room for its committed list once after entering.
    void request_list();

    /// Sends the pending draft's confirmation once every image it needs is
    /// available here, and only for the generation not confirmed yet.
    void confirm_pending();

    /// Sends one item action for the local player; a disabled or observer
    /// player sends nothing.
    void submit_action(item::action_kind kind, item::action_request request);

    /// Sends one admin item creation or update to the room.
    /// @throws std::bad_alloc when packing the record allocates.
    void submit_create(const item::definition &entry);

    /// @throws std::bad_alloc when packing the record allocates.
    void submit_update(const item::definition &entry);

    /// Asks the room to delete one item by id.
    void submit_delete(std::uint32_t id);

    /// Starts normalizing one operator-chosen image on a worker thread and
    /// offering the WebP result as an item image that later definitions can
    /// reference.
    /// @throws std::bad_alloc when queueing allocates.
    void submit_image(std::string_view source_path);

    /// Collects finished image preparations and offers their results.
    void pump_images();

    /// Removes the temporary item images this session created.
    void clear();

    /// Whether the local player may act on items now.
    [[nodiscard]] bool can_act() const;

    /// Whether the server waits for this client to confirm a pending item
    /// draft, so the item screen shows the sync state instead of saving.
    [[nodiscard]] bool sync_pending() const;

    /// Whether a picked item image is still being prepared on a worker.
    [[nodiscard]] bool image_pending() const;

    /// The newest admin item outcome, with the request it answers.
    [[nodiscard]] item::admin_result admin_result() const;

    /// The local cache path of one committed item image, empty until the image
    /// is available on this machine and the screen may draw it.
    /// @throws std::bad_alloc when copying the path allocates.
    [[nodiscard]] std::string
    image_path(const std::array<std::uint8_t, item::hash_size> &hash) const;

    /// The sequence of the newest item outcome; the item screen compares it
    /// with the one it last showed.
    [[nodiscard]] std::uint64_t feedback_generation() const;

    /// The localized text of the newest item outcome, empty before the first.
    [[nodiscard]] std::string feedback_text() const;

    /// The newest prepared item image, with its own advancing sequence.
    [[nodiscard]] item::image_upload image_result() const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_ITEMS_H
