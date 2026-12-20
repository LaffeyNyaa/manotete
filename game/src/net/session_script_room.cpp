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
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_messages_internal.h"
#include "manotete/game/script/room_snapshot.h"

namespace manotete::game::net {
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

bool pending_upload(const session &session_data, std::string_view name) {
    return std::ranges::any_of(session_data.pending_script_uploads,
                               [name](const pending_script_upload &upload) {
                                   return upload.active && upload.name == name;
                               });
}

bool listed_room_script(const session &session_data, std::string_view name) {
    return std::ranges::any_of(session_data.room_scripts,
                               [name](const message_script_entry &row) {
                                   return wire_text(row.name) == name;
                               });
}

/// Every name the room lists or this machine is still adding, so two local
/// uploads cannot race for the same name and the room's capacity is checked
/// before a whole archive is packed.
std::size_t occupied_script_slots(const session &session_data) {
    std::vector<std::string> names;

    names.reserve(session_data.room_scripts.size() +
                  session_data.pending_script_uploads.size());

    for (const message_script_entry &row : session_data.room_scripts) {
        const std::string_view name = wire_text(row.name);

        if (!name.empty() && std::ranges::find(names, name) == names.end()) {
            names.emplace_back(name);
        }
    }

    for (const pending_script_upload &upload :
         session_data.pending_script_uploads) {
        if (upload.active &&
            std::ranges::find(names, upload.name) == names.end()) {
            names.push_back(upload.name);
        }
    }

    return names.size();
}

void handle_build_failure(session &session_data, std::string_view rel,
                          script::room_snapshot_status status) {
    const auto found =
        std::ranges::find_if(session_data.pending_script_uploads,
                             [rel](const pending_script_upload &upload) {
                                 return upload.rel == rel;
                             });

    if (found != session_data.pending_script_uploads.end()) {
        found->active = false;
        engine::platform::file::remove_quiet(found->path);
    }

    set_script_feedback(session_data, build_error_key(status));
}
} // namespace

void set_script_feedback(session &session_data, std::string_view key) {
    session_data.script_feedback_key.assign(key);
    ++session_data.script_feedback_seq;
}

void submit_room_script_add(session &session_data, std::string_view name) {
    if (session_data.game == nullptr || session_data.game->data == nullptr) {
        return;
    }

    const std::string wanted = data::name_trim(name);

    if (wanted.empty()) {
        set_script_feedback(session_data, key::playScriptErrorInvalidName);
        return;
    }

    const data::store &data = *session_data.game->data;
    const data::script_document *document = find_library_script(data, wanted);

    if (document == nullptr) {
        set_script_feedback(session_data, key::playScriptErrorNotFound);
        return;
    }

    const std::string script_name = document->name;

    auto source = std::make_shared<script::room_snapshot_source>(
        script::capture_room_snapshot_source(data));

    if (pending_upload(session_data, script_name) ||
        listed_room_script(session_data, script_name)) {
        set_script_feedback(session_data, key::playScriptErrorDuplicateName);
        return;
    }

    if (occupied_script_slots(session_data) >= max_room_scripts) {
        set_script_feedback(session_data, key::playScriptErrorCapacity);
        return;
    }

    const std::string &user_dir = data.user_dir();

    if (user_dir.empty()) {
        set_script_feedback(session_data, key::playScriptBuildFailed);
        return;
    }

    const std::string directory = engine::platform::file::join(
        {.directory = user_dir, .name = snapshot_directory});

    if (!engine::platform::file::make_dir(directory)) {
        set_script_feedback(session_data, key::playScriptBuildFailed);
        return;
    }

    const std::string token =
        engine::platform::file::random_token(snapshot_token_length);

    const std::string file_name = token + ".zip";

    pending_script_upload upload;
    upload.name = script_name;
    upload.rel = std::string(snapshot_directory) + "/" + file_name;

    upload.path = engine::platform::file::join(
        {.directory = directory, .name = file_name});

    upload.scenes = static_cast<std::uint32_t>(document->scenes.size());
    upload.lines = script_line_count(*document);
    session_data.pending_script_uploads.push_back(std::move(upload));

    if (session_data.hashes == nullptr) {
        handle_build_failure(session_data,
                             session_data.pending_script_uploads.back().rel,
                             script::room_snapshot_status::Failed);

        return;
    }

    auto job = std::make_shared<script_build_job>();
    job->name = script_name;
    job->rel = session_data.pending_script_uploads.back().rel;
    job->path = session_data.pending_script_uploads.back().path;

    session *owner = &session_data;

    const bool submitted = session_data.hashes->submit({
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
        handle_build_failure(session_data, job->rel,
                             script::room_snapshot_status::Failed);
    }
}

void pump_script_uploads(session &session_data) {
    std::deque<std::shared_ptr<script_build_job>> done;

    {
        const std::scoped_lock lock(session_data.script_build_mutex);
        done.swap(session_data.script_build_done);
    }

    for (const std::shared_ptr<script_build_job> &job : done) {
        if (job == nullptr) {
            continue;
        }

        auto found =
            std::ranges::find_if(session_data.pending_script_uploads,
                                 [&job](const pending_script_upload &upload) {
                                     return upload.rel == job->rel;
                                 });

        if (found == session_data.pending_script_uploads.end() ||
            !found->active) {
            engine::platform::file::remove_quiet(job->path);
            continue;
        }

        if (job->status != script::room_snapshot_status::Ok) {
            handle_build_failure(session_data, job->rel, job->status);
            continue;
        }

        message_script_add add{};
        wire_copy(add.name, found->name);
        wire_copy(add.snapshot, found->rel);
        client_send(session_data, msg::ScriptAdd, &add, sizeof(add));

        queue_offer_path(session_data, found->rel, found->path,
                         resource_kind::ScriptSnapshot, 0);

        found->offered = true;
    }
}

void apply_room_script_list(session &session_data,
                            const message_script_list &list) {
    const std::size_t count = std::min<std::size_t>(
        static_cast<std::size_t>(list.count), max_room_scripts);

    session_data.room_scripts.clear();
    session_data.room_scripts.reserve(count);

    for (std::size_t index = 0; index < count; ++index) {
        const message_script_entry &row = list.scripts.at(index);

        if (wire_text(row.name).empty()) {
            continue;
        }

        session_data.room_scripts.push_back(row);
    }

    for (pending_script_upload &upload : session_data.pending_script_uploads) {
        if (upload.active && listed_room_script(session_data, upload.name)) {
            upload.active = false;
        }
    }
}

void apply_room_script_result(session &session_data,
                              const message_script_result &result) {
    if (result.action > static_cast<std::uint8_t>(script_action::Stop)) {
        return;
    }

    const auto action = static_cast<script_action>(result.action);
    const std::string name = data::name_trim(wire_text(result.name));

    if (result.ok != 0) {
        set_script_feedback(session_data, {});
        return;
    }

    if (action == script_action::Add) {
        const auto found =
            std::ranges::find_if(session_data.pending_script_uploads,
                                 [&name](const pending_script_upload &upload) {
                                     return upload.name == name;
                                 });

        if (found != session_data.pending_script_uploads.end()) {
            found->active = false;
        }
    }

    if (result.reason > static_cast<std::uint8_t>(script_error::UploadFailed)) {
        set_script_feedback(session_data, key::playScriptUploadFailed);
        return;
    }

    set_script_feedback(
        session_data,
        script_error_key(static_cast<script_error>(result.reason)));
}

void clear_script_uploads(session &session_data) {
    for (const pending_script_upload &upload :
         session_data.pending_script_uploads) {
        if (!upload.path.empty()) {
            engine::platform::file::remove_quiet(upload.path);
        }
    }

    session_data.pending_script_uploads.clear();

    const std::scoped_lock lock(session_data.script_build_mutex);
    session_data.script_build_done.clear();
}
} // namespace manotete::game::net
