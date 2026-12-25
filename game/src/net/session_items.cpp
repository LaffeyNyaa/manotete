#include "manotete/game/net/session_items.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/store.h"
#include "manotete/game/item/item_image.h"
#include "manotete/game/net/protocol_item.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::net {
struct session_items::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    /// Reports a preparation that could not start or finish, so the editor
    /// always sees an answer for the image it picked.
    void fail_image() const {
        auto &ctx = session_->context();

        ctx.item_image_latest = {
            .sequence = ctx.item_image_latest.sequence + 1,
            .ok = false,
            .rel = {},
        };
    }

    /// Removes the temporary item images this session created.
    /// @return False when the session context or one removal threw, because
    /// destruction must not throw after the session is already closing.
    [[nodiscard]] bool remove_images() const {
        try {
            auto &ctx = session_->context();

            for (const std::string &path : ctx.item_image_paths) {
                engine::platform::file::file_io::remove_quiet(path);
            }
        } catch (const std::exception &) {
            return false;
        }

        return true;
    }

    ~impl() { [[maybe_unused]] const bool removed = remove_images(); }
};

session_items::session_items(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_items::~session_items() = default;

namespace {
std::string_view error_key(std::uint8_t reason) {
    switch (static_cast<item_error>(reason)) {
    case item_error::NotAdmin:
        return engine::i18n::key::itemErrorNotAdmin;

    case item_error::InvalidName:
        return engine::i18n::key::itemErrorInvalidName;

    case item_error::Capacity:
        return engine::i18n::key::itemErrorCapacity;

    case item_error::NotFound:
        return engine::i18n::key::itemErrorNotFound;

    case item_error::InvalidLocation:
        return engine::i18n::key::itemErrorInvalidLocation;

    case item_error::InvalidImage:
        return engine::i18n::key::itemErrorInvalidImage;

    case item_error::Pending:
        return engine::i18n::key::itemErrorPending;

    case item_error::None:
        break;
    }

    return engine::i18n::key::itemResultOk;
}

item::admin_action admin_action_from(std::uint8_t action) {
    switch (static_cast<item_admin_action>(action)) {
    case item_admin_action::Create:
        return item::admin_action::Create;

    case item_admin_action::Update:
        return item::admin_action::Update;

    case item_admin_action::Delete:
        return item::admin_action::Delete;

    case item_admin_action::Action:
        break;
    }

    return item::admin_action::Action;
}
} // namespace

void session_items::apply_list(const void *data, std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const engine::core::const_byte_span bytes{
        static_cast<const std::byte *>(data), size};

    message_item_list header{};
    std::vector<message_item_record> records;

    if (!protocol_wire::decode_item_list(bytes, header, records)) {
        return;
    }

    std::vector<item::definition> items;
    items.reserve(records.size());

    for (const message_item_record &record : records) {
        items.push_back(item_definition_from(record));
    }

    if (header.pending != 0) {
        if (ctx.item_pending_active &&
            header.generation < ctx.pending_item_generation) {
            return;
        }

        ctx.pending_items = std::move(items);
        ctx.pending_item_generation = header.generation;
        ctx.item_pending_active = true;

        confirm_pending();
        return;
    }

    if (header.generation < ctx.item_generation) {
        return;
    }

    ctx.item_generation = header.generation;
    ctx.item_pending_active = false;
    ctx.pending_items.clear();
    ctx.pending_item_generation = 0;
    ctx.item_confirmed_generation = 0;

    play::room::apply_item_list(session_.room(), std::move(items));
}

void session_items::apply_delete(const message_item_delete &remove) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    play::room::apply_item_delete(session_.room(), remove.id);
}

void session_items::apply_result(const message_item_result &result) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!item_result_valid(result)) {
        return;
    }

    ctx.item_feedback_ok = result.ok != 0;

    ctx.item_feedback_key = result.ok != 0
                                ? std::string(engine::i18n::key::itemResultOk)
                                : std::string(error_key(result.reason));

    ctx.item_feedback_action = admin_action_from(result.action);
    ctx.item_feedback_item = result.item_id;
    ++ctx.item_feedback_seq;
}

void session_items::apply_event(const message_item_event &event) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!item_event_valid(event)) {
        return;
    }

    if (ctx.game != nullptr && ctx.game->recordings().recorder() != nullptr) {
        ctx.game->recordings().recorder()->capture_item(event);
    }

    play::room::handle_item_event(session_.room(), item_event_from(event));
}

void session_items::request_list() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.item_list_requested) {
        return;
    }

    ctx.item_list_requested = true;

    const std::uint32_t empty = 0;
    session_.client_send(msg::ItemListRequest, &empty, sizeof(empty));
}

void session_items::confirm_pending() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.item_pending_active) {
        return;
    }

    if (ctx.item_confirmed_generation == ctx.pending_item_generation) {
        return;
    }

    if (ctx.resources == nullptr) {
        return;
    }

    for (const item::definition &entry : ctx.pending_items) {
        if (!entry.has_image) {
            continue;
        }

        const std::array<std::uint8_t, item::hash_size> hash = entry.image_hash;

        const std::optional<int> index =
            ctx.resources->find_hash(std::as_bytes(std::span(hash)));

        if (!index.has_value()) {
            return;
        }

        const std::span<const resource_entry> entries =
            ctx.resources->entries();

        if (!entries.subspan(static_cast<std::size_t>(*index), 1)
                 .front()
                 .available) {
            return;
        }
    }

    message_item_sync_confirm confirm{};
    confirm.generation = ctx.pending_item_generation;
    session_.client_send(msg::ItemSyncConfirm, &confirm, sizeof(confirm));

    ctx.item_confirmed_generation = ctx.pending_item_generation;
}

void session_items::submit_action(item::action_kind kind,
                                  item::action_request request) {
    [[maybe_unused]] auto &session_ = *impl_->session_;

    if (!can_act()) {
        return;
    }

    message_item_action_request message{};
    message.item = request.item;
    message.target = request.target;
    message.action = static_cast<std::uint8_t>(kind);

    session_.client_send(msg::ItemAction, &message, sizeof(message));
}

void session_items::submit_create(const item::definition &entry) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    const message_item_record record = item_record_message(entry);
    session_.client_send(msg::ItemCreate, &record, sizeof(record));
}

void session_items::submit_update(const item::definition &entry) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    const message_item_record record = item_record_message(entry);
    session_.client_send(msg::ItemUpdate, &record, sizeof(record));
}

void session_items::submit_delete(std::uint32_t id) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    const message_item_delete remove{.id = id};
    session_.client_send(msg::ItemDelete, &remove, sizeof(remove));
}

void session_items::submit_image(std::string_view source_path) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (source_path.empty() || ctx.game == nullptr ||
        ctx.game->data() == nullptr || ctx.hashes == nullptr) {
        impl_->fail_image();
        return;
    }

    const std::string &user_dir = ctx.game->data()->user_dir();

    if (user_dir.empty()) {
        impl_->fail_image();
        return;
    }

    constexpr std::string_view image_directory = "item_images";
    constexpr std::size_t token_length = 12;

    const std::string directory = engine::platform::file::join(
        {.directory = user_dir, .name = image_directory});

    if (!engine::platform::file::file_io::make_dir(directory)) {
        impl_->fail_image();
        return;
    }

    const std::string token =
        engine::platform::file::file_io::random_token(token_length);

    auto job = std::make_shared<item_image_job>();
    job->source.assign(source_path);

    job->path = engine::platform::file::join(
        {.directory = directory, .name = token + ".webp"});

    ctx.item_image_paths.push_back(job->path);

    session_context *owner = &ctx;

    ++ctx.item_image_in_flight;

    const bool submitted = ctx.hashes->submit({
        .work =
            [owner, job]() mutable {
                try {
                    if (item::prepare_image(job->source, job->path)) {
                        const std::optional<std::size_t> size =
                            engine::platform::file::file_io::size(job->path);

                        if (size.has_value() && *size > 0U &&
                            *size <= item::item_image_limit) {
                            const engine::core::sha256_digest digest =
                                engine::core::sha256::sha256_file(job->path);

                            std::memcpy(job->hash.data(), digest.data(),
                                        job->hash.size());

                            job->size = static_cast<std::uint32_t>(*size);
                            job->ok = true;
                        }
                    }
                } catch (const std::exception &) {
                    job->ok = false;
                }

                try {
                    const std::scoped_lock lock(owner->item_image_mutex);
                    owner->item_image_done.push_back(std::move(job));
                } catch (...) {
                    [[maybe_unused]] const std::exception_ptr ignored =
                        std::current_exception();
                }
            },
        .discard = {},
    });

    if (!submitted) {
        --ctx.item_image_in_flight;
        impl_->fail_image();
    }
}

void session_items::pump_images() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::deque<std::shared_ptr<item_image_job>> done;

    {
        const std::scoped_lock lock(ctx.item_image_mutex);
        done.swap(ctx.item_image_done);
    }

    for (const std::shared_ptr<item_image_job> &job : done) {
        if (job == nullptr) {
            continue;
        }

        if (ctx.item_image_in_flight > 0) {
            --ctx.item_image_in_flight;
        }

        item::image_upload result;
        result.sequence = ctx.item_image_latest.sequence + 1;

        if (job->ok) {
            result.ok = true;
            result.hash = job->hash;
            result.size = job->size;
            result.rel = item::image_rel(job->hash);

            session_.queue_offer_path(result.rel, job->path,
                                      resource_kind::ItemImage, 0);
        } else {
            engine::platform::file::file_io::remove_quiet(job->path);
        }

        ctx.item_image_latest = std::move(result);
    }
}

void session_items::clear() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    for (const std::string &path : ctx.item_image_paths) {
        engine::platform::file::file_io::remove_quiet(path);
    }

    ctx.item_image_paths.clear();
    ctx.item_image_in_flight = 0;

    const std::scoped_lock lock(ctx.item_image_mutex);
    ctx.item_image_done.clear();
}

[[nodiscard]] bool session_items::can_act() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.current_stage != stage::Playing || ctx.room->observer) {
        return false;
    }

    const session_player *self = ctx.room->self();

    return self != nullptr && self->info.in_game != 0;
}

[[nodiscard]] bool session_items::sync_pending() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return ctx.item_pending_active;
}

[[nodiscard]] bool session_items::image_pending() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return ctx.item_image_in_flight > 0;
}

[[nodiscard]] item::admin_result session_items::admin_result() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    return {
        .sequence = ctx.item_feedback_seq,
        .ok = ctx.item_feedback_ok,
        .action = ctx.item_feedback_action,
        .item_id = ctx.item_feedback_item,
        .reason_key = ctx.item_feedback_key,
    };
}

[[nodiscard]] std::string session_items::image_path(
    const std::array<std::uint8_t, item::hash_size> &hash) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.resources == nullptr) {
        return {};
    }

    const std::optional<int> index =
        ctx.resources->find_hash(std::as_bytes(std::span(hash)));

    if (!index.has_value()) {
        return {};
    }

    const std::span<const resource_entry> entries = ctx.resources->entries();

    const resource_entry &entry =
        entries.subspan(static_cast<std::size_t>(*index), 1).front();

    return entry.available ? entry.path : std::string{};
}

[[nodiscard]] std::uint64_t session_items::feedback_generation() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return ctx.item_feedback_seq;
}

[[nodiscard]] std::string session_items::feedback_text() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.item_feedback_key.empty()) {
        return {};
    }

    return std::string(engine::i18n::tr(ctx.item_feedback_key));
}

[[nodiscard]] item::image_upload session_items::image_result() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return ctx.item_image_latest;
}
} // namespace manotete::game::net
