#include "manotete/game/core/package_flow.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <memory>
#include <ranges>
#include <string>
#include <utility>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::core {
struct package_flow::impl {
    game *owner;
    std::unique_ptr<package_import_job> package_job;
    std::unique_ptr<package_export_job> package_export;
    std::unique_ptr<script_package_job> script_package;
    std::size_t package_revision = 0;
    package_modal package_modal_active = package_modal::None;
    std::string package_message;
    std::string package_overwrite_text;
    bool package_busy = false;
    bool package_export_busy = false;

    explicit impl(game &owner_ref) : owner(&owner_ref) {}

    void show_script_message(std::string message) const {
        std::unique_ptr<ui::script_state> &view = owner->script_view_slot();

        if (view == nullptr) {
            view = std::make_unique<ui::script_state>();
        }

        view->message = std::move(message);
        view->message_modal.sync(true);
    }

    /// The script the export acts on: the editor's selection while editing it,
    /// otherwise the one the list last synced.
    /// @return Computed count or index.
    [[nodiscard]] std::size_t export_script_index() const {
        std::size_t index = owner->script_editor().script_index;
        const ui::script_state *view = owner->script_view();

        if (view != nullptr && view->synced_script.has_value()) {
            index = *view->synced_script;
        }

        return index;
    }

    void import_script_package(const std::string &path) {
        data::store *store = owner->data();
        engine::core::task_pool *pool = owner->tasks();

        if (store == nullptr || pool == nullptr || script_package != nullptr) {
            return;
        }

        auto job = std::make_unique<script_package_job>();
        job->importing = true;

        script_package_job *raw = job.get();
        raw->path = path;
        script_package = std::move(job);
        package_busy = true;

        const bool submitted = pool->submit({
            .work =
                [raw, store] {
                    try {
                        const script::package_result result =
                            script::script_package_io::stage_script_import(
                                *store, raw->path, raw->document,
                                raw->imported_id);

                        raw->ok = result.ok;
                        raw->error = result.error;
                    } catch (const std::exception &) {
                        raw->ok = false;

                        raw->error = std::string(engine::i18n::tr(
                            engine::i18n::key::scriptErrorInvalidPackage));
                    }

                    raw->finished.store(true, std::memory_order_release);
                },
            .discard = [] {},
        });

        if (!submitted) {
            script_package.reset();
            package_busy = false;

            show_script_message(std::string(
                engine::i18n::tr(engine::i18n::key::errImportFailed)));
        }
    }

    void export_script_package(const std::string &path) {
        data::store *store = owner->data();
        engine::core::task_pool *pool = owner->tasks();

        if (store == nullptr || pool == nullptr || script_package != nullptr) {
            return;
        }

        const std::size_t index = export_script_index();

        if (index >= store->scripts().size()) {
            show_script_message(std::string(
                engine::i18n::tr(engine::i18n::key::scriptNoSelection)));

            return;
        }

        auto job = std::make_unique<script_package_job>();
        job->importing = false;

        script_package_job *raw = job.get();
        raw->path = path;
        raw->document = store->scripts().at(index);
        script_package = std::move(job);
        package_export_busy = true;

        const bool submitted = pool->submit({
            .work =
                [raw, store] {
                    try {
                        const script::package_result result =
                            script::script_package_io::export_script(
                                *store, raw->document, raw->path);

                        raw->ok = result.ok;
                        raw->error = result.error;
                    } catch (const std::exception &) {
                        raw->ok = false;

                        raw->error = std::string(engine::i18n::tr(
                            engine::i18n::key::scriptErrorSave));
                    }

                    raw->finished.store(true, std::memory_order_release);
                },
            .discard = [] {},
        });

        if (!submitted) {
            script_package.reset();
            package_export_busy = false;

            show_script_message(std::string(
                engine::i18n::tr(engine::i18n::key::errSaveFailed)));
        }
    }

    void poll_script_package() {
        script_package_job *job = script_package.get();

        if (job == nullptr || !job->finished.load(std::memory_order_acquire)) {
            return;
        }

        const bool importing = job->importing;
        const bool ok = job->ok;
        std::string error = std::move(job->error);
        std::string imported_id = std::move(job->imported_id);
        data::script_document document = std::move(job->document);

        script_package.reset();
        package_busy = false;
        package_export_busy = false;

        if (importing) {
            if (!ok) {
                if (error.empty()) {
                    error = std::string(engine::i18n::tr(
                        engine::i18n::key::scriptErrorInvalidPackage));
                }

                show_script_message(std::move(error));
                return;
            }

            // The worker wrote the files only, so the store changes on this
            // thread.
            data::store *store = owner->data();
            store->scripts().push_back(std::move(document));

            const auto found = std::ranges::find(store->scripts(), imported_id,
                                                 &data::script_document::id);

            if (found != store->scripts().end()) {
                owner->script_editor().script_index =
                    static_cast<std::size_t>(found - store->scripts().begin());
            }

            show_script_message(std::string(
                engine::i18n::tr(engine::i18n::key::scriptImportOk)));

            return;
        }

        if (!ok) {
            owner->dialogs().pump_file_failures();

            if (!owner->dialogs().error_open()) {
                if (error.empty()) {
                    error = std::string(
                        engine::i18n::tr(engine::i18n::key::scriptErrorSave));
                }

                show_script_message(std::move(error));
            }

            return;
        }

        show_script_message(
            std::string(engine::i18n::tr(engine::i18n::key::scriptExportOk)));
    }

    void shutdown() {
        script_package.reset();
        package_export.reset();
        package_job.reset();
        package_busy = false;
        package_export_busy = false;
    }
};

package_flow::package_flow(game &owner)
    : impl_(std::make_unique<impl>(owner)) {}

package_flow::~package_flow() = default;

game &package_flow::owner() const { return *impl_->owner; }

void package_flow::import_script_package(const std::string &path) {
    impl_->import_script_package(path);
}

void package_flow::export_script_package(const std::string &path) {
    impl_->export_script_package(path);
}

void package_flow::poll_script_package() { impl_->poll_script_package(); }

void package_flow::shutdown() { impl_->shutdown(); }

package_modal package_flow::active_modal() const {
    return impl_->package_modal_active;
}

void package_flow::set_active_modal(package_modal value) {
    impl_->package_modal_active = value;
}

bool package_flow::busy() const { return impl_->package_busy; }

void package_flow::set_busy(bool value) { impl_->package_busy = value; }

bool package_flow::export_busy() const { return impl_->package_export_busy; }

void package_flow::set_export_busy(bool value) {
    impl_->package_export_busy = value;
}

std::size_t package_flow::revision() const { return impl_->package_revision; }

void package_flow::set_revision(std::size_t value) {
    impl_->package_revision = value;
}

std::string &package_flow::message() { return impl_->package_message; }

std::string &package_flow::overwrite_text() {
    return impl_->package_overwrite_text;
}

package_import_job *package_flow::import_job() {
    return impl_->package_job.get();
}

package_export_job *package_flow::export_job() {
    return impl_->package_export.get();
}

script_package_job *package_flow::script_job() {
    return impl_->script_package.get();
}

void package_flow::set_import_job(std::unique_ptr<package_import_job> job) {
    impl_->package_job = std::move(job);
}

void package_flow::set_export_job(std::unique_ptr<package_export_job> job) {
    impl_->package_export = std::move(job);
}

void package_flow::set_script_job(std::unique_ptr<script_package_job> job) {
    impl_->script_package = std::move(job);
}

void package_flow::reset_import_job() { impl_->package_job.reset(); }

void package_flow::reset_export_job() { impl_->package_export.reset(); }

void package_flow::reset_script_job() { impl_->script_package.reset(); }
} // namespace manotete::game::core
