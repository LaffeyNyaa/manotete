#include "manotete/game/net/session_scripts.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/script/room_snapshot.h"

namespace manotete::game::net {
struct session_scripts::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_scripts::session_scripts(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_scripts::~session_scripts() = default;

namespace {
namespace key = engine::i18n::key;

constexpr std::string_view snapshot_directory = "room-scripts/snapshots";
constexpr std::size_t snapshot_token_length = 32;

std::string_view script_error_key(script_error reason) {
    switch (reason) {
    case script_error::NotAdmin:
        return key::playScriptErrorNotAdmin;
    case script_error::DuplicateName:
        return key::playScriptErrorDuplicateName;
    case script_error::Capacity:
        return key::playScriptErrorCapacity;
    case script_error::InvalidName:
        return key::playScriptErrorInvalidName;
    case script_error::InvalidSnapshot:
        return key::playScriptErrorInvalidSnapshot;
    case script_error::SnapshotMissing:
        return key::playScriptErrorSnapshotMissing;
    case script_error::SnapshotInvalid:
        return key::playScriptErrorSnapshotInvalid;
    case script_error::SnapshotTooLarge:
        return key::playScriptErrorSnapshotTooLarge;
    case script_error::NotReady:
        return key::playScriptErrorNotReady;
    case script_error::AlreadyPlaying:
        return key::playScriptErrorAlreadyPlaying;
    case script_error::NotFound:
        return key::playScriptErrorNotFound;
    case script_error::StorageFailed:
        return key::playScriptErrorStorageFailed;
    case script_error::UploadFailed:
        return key::playScriptErrorUploadFailed;
    case script_error::None:
        break;
    }

    return key::playScriptUploadFailed;
}

std::string_view build_error_key(script::room_snapshot_status status) {
    switch (status) {
    case script::room_snapshot_status::FileTooLarge:
    case script::room_snapshot_status::TooManyFiles:
    case script::room_snapshot_status::TotalTooLarge:
        return key::playScriptBuildTooLarge;
    case script::room_snapshot_status::Ok:
    case script::room_snapshot_status::ScriptMissing:
    case script::room_snapshot_status::FileMissing:
    case script::room_snapshot_status::WriteFailed:
    case script::room_snapshot_status::Failed:
        break;
    }

    return key::playScriptBuildFailed;
}

std::uint32_t script_line_count(const data::script_document &document) {
    std::uint32_t lines = 0;

    for (const data::script_scene_entry &scene : document.scenes) {
        lines += static_cast<std::uint32_t>(scene.lines.size());
    }

    return lines;
}

/// The script document a library name or id resolves to, or null when this
/// machine has no such script.
/// @param data Store holding the in-memory library and its documents.
/// @param name Borrowed display or entity name; caller keeps ownership.
/// @return Borrowed result, or nullptr when none is available.
/// @throws std::bad_alloc when allocating state or buffers.
const data::script_document *find_library_script(const data::store &data,
                                                 std::string_view name) {
    const std::vector<data::script_document> &documents = data.scripts();

    auto found =
        std::ranges::find(documents, name, &data::script_document::name);

    if (found == documents.end()) {
        found = std::ranges::find(documents, name, &data::script_document::id);
    }

    return found != documents.end() ? &*found : nullptr;
}
} // namespace

[[nodiscard]] bool
session_scripts::pending_upload(std::string_view name) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    return std::ranges::any_of(ctx.pending_script_uploads,
                               [name](const pending_script_upload &upload) {
                                   return upload.active && upload.name == name;
                               });
}

[[nodiscard]] bool
session_scripts::listed_room_script(std::string_view name) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    return std::ranges::any_of(ctx.room_scripts,
                               [name](const message_script_entry &row) {
                                   return wire_text(row.name) == name;
                               });
}

/// Every name the room lists or this machine is still adding, so two local
/// uploads cannot race for the same name and the room's capacity is checked
/// before a whole archive is packed.
/// @return Computed count or index.
/// @throws std::bad_alloc when allocating state or buffers.
[[nodiscard]] std::size_t session_scripts::occupied_script_slots() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::vector<std::string> names;

    names.reserve(ctx.room_scripts.size() + ctx.pending_script_uploads.size());

    for (const message_script_entry &row : ctx.room_scripts) {
        const std::string_view name = wire_text(row.name);

        if (!name.empty() && std::ranges::find(names, name) == names.end()) {
            names.emplace_back(name);
        }
    }

    for (const pending_script_upload &upload : ctx.pending_script_uploads) {
        if (upload.active &&
            std::ranges::find(names, upload.name) == names.end()) {
            names.push_back(upload.name);
        }
    }

    return names.size();
}

void session_scripts::handle_build_failure(
    std::string_view rel, script::room_snapshot_status status) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const auto found = std::ranges::find_if(
        ctx.pending_script_uploads, [rel](const pending_script_upload &upload) {
            return upload.rel == rel;
        });

    if (found != ctx.pending_script_uploads.end()) {
        found->active = false;
        engine::platform::file::file_io::remove_quiet(found->path);
    }

    session_.set_script_feedback(build_error_key(status));
}

void session_scripts::set_script_feedback(std::string_view key) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    ctx.script_feedback_key.assign(key);
    ++ctx.script_feedback_seq;
}

void session_scripts::submit_room_script_add(std::string_view name) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.game == nullptr || ctx.game->data() == nullptr) {
        return;
    }

    const std::string wanted = data::name_trim(name);

    if (wanted.empty()) {
        session_.set_script_feedback(key::playScriptErrorInvalidName);
        return;
    }

    const data::store &data = *ctx.game->data();
    const data::script_document *document = find_library_script(data, wanted);

    if (document == nullptr) {
        session_.set_script_feedback(key::playScriptErrorNotFound);
        return;
    }

    const std::string script_name = document->name;

    auto source = std::make_shared<script::room_snapshot_source>(
        script::capture_room_snapshot_source(data));

    if (session_.pending_upload(script_name) ||
        session_.listed_room_script(script_name)) {
        session_.set_script_feedback(key::playScriptErrorDuplicateName);
        return;
    }

    if (session_.occupied_script_slots() >= max_room_scripts) {
        session_.set_script_feedback(key::playScriptErrorCapacity);
        return;
    }

    const std::string &user_dir = data.user_dir();

    if (user_dir.empty()) {
        session_.set_script_feedback(key::playScriptBuildFailed);
        return;
    }

    const std::string directory = engine::platform::file::join(
        {.directory = user_dir, .name = snapshot_directory});

    if (!engine::platform::file::file_io::make_dir(directory)) {
        session_.set_script_feedback(key::playScriptBuildFailed);
        return;
    }

    const std::string token =
        engine::platform::file::file_io::random_token(snapshot_token_length);

    const std::string file_name = token + ".zip";

    pending_script_upload upload;
    upload.name = script_name;
    upload.rel = std::string(snapshot_directory) + "/" + file_name;

    upload.path = engine::platform::file::join(
        {.directory = directory, .name = file_name});

    upload.scenes = static_cast<std::uint32_t>(document->scenes.size());
    upload.lines = script_line_count(*document);
    ctx.pending_script_uploads.push_back(std::move(upload));

    if (ctx.hashes == nullptr) {
        session_.handle_build_failure(ctx.pending_script_uploads.back().rel,
                                      script::room_snapshot_status::Failed);

        return;
    }

    auto job = std::make_shared<script_build_job>();
    job->name = script_name;
    job->rel = ctx.pending_script_uploads.back().rel;
    job->path = ctx.pending_script_uploads.back().path;

    session_context *owner = &ctx;

    const bool submitted = ctx.hashes->submit({
        .work =
            [owner, source, job] {
                try {
                    script::room_snapshot_result result =
                        script::build_room_snapshot(*source, job->name,
                                                    job->path);

                    job->status = result.status;
                    job->detail = std::move(result.detail);
                } catch (const std::exception &) {
                    job->status = script::room_snapshot_status::Failed;
                    job->detail = job->name;
                } catch (...) {
                    job->status = script::room_snapshot_status::Failed;
                }

                try {
                    const std::scoped_lock lock(owner->script_build_mutex);
                    owner->script_build_done.push_back(job);
                } catch (...) {
                    [[maybe_unused]] const std::exception_ptr ignored =
                        std::current_exception();
                }
            },
        .discard = {},
    });

    if (!submitted) {
        session_.handle_build_failure(job->rel,
                                      script::room_snapshot_status::Failed);
    }
}

void session_scripts::pump_script_uploads() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::deque<std::shared_ptr<script_build_job>> done;

    {
        const std::scoped_lock lock(ctx.script_build_mutex);
        done.swap(ctx.script_build_done);
    }

    for (const std::shared_ptr<script_build_job> &job : done) {
        if (job == nullptr) {
            continue;
        }

        auto found =
            std::ranges::find_if(ctx.pending_script_uploads,
                                 [&job](const pending_script_upload &upload) {
                                     return upload.rel == job->rel;
                                 });

        if (found == ctx.pending_script_uploads.end() || !found->active) {
            engine::platform::file::file_io::remove_quiet(job->path);
            continue;
        }

        if (job->status != script::room_snapshot_status::Ok) {
            session_.handle_build_failure(job->rel, job->status);
            continue;
        }

        message_script_add add{};
        wire_copy(add.name, found->name);
        wire_copy(add.snapshot, found->rel);
        session_.client_send(msg::ScriptAdd, &add, sizeof(add));

        session_.queue_offer_path(found->rel, found->path,
                                  resource_kind::ScriptSnapshot, 0);

        found->offered = true;
    }
}

void session_scripts::apply_room_script_list(const message_script_list &list) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const std::size_t count = std::min<std::size_t>(
        static_cast<std::size_t>(list.count), max_room_scripts);

    ctx.room_scripts.clear();
    ctx.room_scripts.reserve(count);

    for (std::size_t index = 0; index < count; ++index) {
        const message_script_entry &row = list.scripts.at(index);

        if (wire_text(row.name).empty()) {
            continue;
        }

        ctx.room_scripts.push_back(row);
    }

    for (pending_script_upload &upload : ctx.pending_script_uploads) {
        if (upload.active && session_.listed_room_script(upload.name)) {
            upload.active = false;
        }
    }
}

void session_scripts::apply_room_script_result(
    const message_script_result &result) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (result.action > static_cast<std::uint8_t>(script_action::Stop)) {
        return;
    }

    const auto action = static_cast<script_action>(result.action);
    const std::string name = data::name_trim(wire_text(result.name));

    if (result.ok != 0) {
        session_.set_script_feedback({});
        return;
    }

    if (action == script_action::Add) {
        const auto found =
            std::ranges::find_if(ctx.pending_script_uploads,
                                 [&name](const pending_script_upload &upload) {
                                     return upload.name == name;
                                 });

        if (found != ctx.pending_script_uploads.end()) {
            found->active = false;
        }
    }

    if (result.reason > static_cast<std::uint8_t>(script_error::UploadFailed)) {
        session_.set_script_feedback(key::playScriptUploadFailed);
        return;
    }

    session_.set_script_feedback(
        script_error_key(static_cast<script_error>(result.reason)));
}

void session_scripts::clear_script_uploads() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    for (const pending_script_upload &upload : ctx.pending_script_uploads) {
        if (!upload.path.empty()) {
            engine::platform::file::file_io::remove_quiet(upload.path);
        }
    }

    ctx.pending_script_uploads.clear();

    const std::scoped_lock lock(ctx.script_build_mutex);
    ctx.script_build_done.clear();
}

[[nodiscard]] bool session_scripts::script_available() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.host) {
        return ctx.server_state != nullptr;
    }

    return ctx.client != nullptr && ctx.welcome_received &&
           ctx.current_stage != stage::Idle &&
           ctx.current_stage != stage::Connecting &&
           ctx.current_stage != stage::Closed;
}

[[nodiscard]] std::vector<std::string> session_scripts::script_library() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::vector<std::string> names;

    if (!script_available() || !ctx.room->admin_logged || ctx.game == nullptr ||
        ctx.game->data() == nullptr) {
        return names;
    }

    const auto &documents = ctx.game->data()->scripts();

    names.reserve(documents.size());

    std::ranges::transform(
        documents, std::back_inserter(names),
        [](const data::script_document &document) { return document.name; });

    return names;
}

[[nodiscard]] std::vector<play::script_entry>
session_scripts::script_added() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::vector<play::script_entry> entries;

    if (!script_available() || !ctx.room->admin_logged) {
        return entries;
    }

    if (ctx.host) {
        if (ctx.server_state == nullptr) {
            return entries;
        }

        entries.reserve(ctx.server_state->scripts().size());

        for (const server_script &published : ctx.server_state->scripts()) {
            play::script_entry entry;

            entry.name = published.name;
            entry.scenes = published.scenes;
            entry.lines = published.lines;
            entry.added = true;
            entry.uploading = !published.published;
            entry.published = published.published && published.pending == 0;

            entry.synced =
                entry.published && ctx.server_state->script_ready(published);

            entries.push_back(std::move(entry));
        }

        return entries;
    }

    entries.reserve(ctx.room_scripts.size() +
                    ctx.pending_script_uploads.size());

    for (const message_script_entry &row : ctx.room_scripts) {
        const std::string_view name = wire_text(row.name);

        if (name.empty()) {
            continue;
        }

        play::script_entry entry;
        entry.name.assign(name);
        entry.scenes = row.scenes;
        entry.lines = row.lines;
        entry.added = true;
        entry.uploading = row.uploading != 0;
        entry.published = row.published != 0;
        entry.synced = row.synced != 0;
        entries.push_back(std::move(entry));
    }

    for (const pending_script_upload &upload : ctx.pending_script_uploads) {
        if (!upload.active) {
            continue;
        }

        const bool listed = std::ranges::any_of(
            entries, [&upload](const play::script_entry &entry) {
                return entry.name == upload.name;
            });

        if (listed) {
            continue;
        }

        play::script_entry entry;
        entry.name = upload.name;
        entry.scenes = upload.scenes;
        entry.lines = upload.lines;
        entry.added = true;
        entry.uploading = true;
        entries.push_back(std::move(entry));
    }

    return entries;
}

[[nodiscard]] std::vector<std::string>
session_scripts::script_teleport_scenes() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::vector<std::string> names;

    names.reserve(ctx.room->map.scenes.size());

    std::ranges::transform(
        ctx.room->map.scenes, std::back_inserter(names),
        [](const play::scene &scene_data) { return scene_data.name; });

    return names;
}

[[nodiscard]] bool session_scripts::script_playing() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.host) {
        return ctx.server_state != nullptr &&
               ctx.server_state->script_playback().active;
    }

    return ctx.room->script.active;
}

[[nodiscard]] std::string session_scripts::script_playing_name() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.host) {
        if (ctx.server_state == nullptr ||
            !ctx.server_state->script_playback().active) {
            return {};
        }

        return ctx.server_state->script_playback().name;
    }

    return ctx.room->script.active ? ctx.room->script.name : std::string{};
}

void session_scripts::submit_script_add(std::string_view name) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!script_available() || !ctx.room->admin_logged) {
        return;
    }

    if (ctx.host) {
        if (ctx.server_state == nullptr) {
            return;
        }

        ctx.server_state->script_add(name);
        return;
    }

    session_.submit_room_script_add(name);
}

void session_scripts::submit_script_remove(std::string_view name) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!script_available() || !ctx.room->admin_logged) {
        return;
    }

    if (ctx.host) {
        if (ctx.server_state != nullptr) {
            ctx.server_state->script_remove(name);
        }

        return;
    }

    message_script_remove message{};
    wire_copy(message.name, name);
    session_.client_send(msg::ScriptRemove, &message, sizeof(message));
}

void session_scripts::submit_script_play(std::string_view name,
                                         std::optional<int> teleport_scene) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!script_available() || !ctx.room->admin_logged) {
        return;
    }

    if (ctx.host) {
        if (ctx.server_state != nullptr) {
            ctx.server_state->script_play(name, teleport_scene);
        }

        return;
    }

    message_script_play message{};
    wire_copy(message.name, name);

    if (teleport_scene.has_value()) {
        message.has_teleport = 1;
        message.teleport_scene = static_cast<std::int32_t>(*teleport_scene);
    }

    session_.client_send(msg::ScriptPlay, &message, sizeof(message));
}

void session_scripts::submit_script_stop() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!script_available() || !ctx.room->admin_logged) {
        return;
    }

    if (ctx.host) {
        if (ctx.server_state != nullptr) {
            ctx.server_state->script_stop(false);
        }

        return;
    }

    message_script_stop message{};
    session_.client_send(msg::ScriptStop, &message, sizeof(message));
}

[[nodiscard]] std::uint64_t
session_scripts::script_feedback_generation() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return ctx.script_feedback_seq;
}

[[nodiscard]] std::string session_scripts::script_feedback_text() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.script_feedback_key.empty()) {
        return {};
    }

    return std::string(engine::i18n::tr(ctx.script_feedback_key));
}
} // namespace manotete::game::net
