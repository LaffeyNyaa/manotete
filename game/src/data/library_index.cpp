#include "manotete/game/data/library_index.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/digest_memo.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::game::data {
namespace {
std::string memo_directory(const std::string &user_dir) {
    return engine::platform::file::join({
        .directory = engine::platform::file::join(
            {.directory = user_dir, .name = "cache"}),
        .name = "library_digests",
    });
}

struct walk_state {
    /// Game-form path of the directory SDL is enumerating right now, so the
    /// children are rebuilt with `file::join` instead of SDL's native
    /// separators.
    std::string enumerating;

    std::vector<std::string> files;
    std::vector<std::string> pending;
};

/// SDL's callback gives the directory being walked, but the path is rebuilt
/// from the game-form directory the state carries instead, so the callback
/// leaves that argument unused.
SDL_EnumerationResult SDLCALL walk_entry(void *userdata,
                                         [[maybe_unused]] const char *directory,
                                         const char *const name) {
    auto &state = *static_cast<walk_state *>(userdata);

    const std::string path = engine::platform::file::join(
        {.directory = state.enumerating, .name = name});

    SDL_PathInfo info;

    if (!SDL_GetPathInfo(path.c_str(), &info)) {
        return SDL_ENUM_CONTINUE;
    }

    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        state.pending.push_back(path);
    } else if (info.type == SDL_PATHTYPE_FILE) {
        state.files.push_back(path);
    }

    return SDL_ENUM_CONTINUE;
}

/// Every regular file under the two library folders, sorted so the first file
/// with a digest is the same one on every launch.
std::vector<std::string> library_files(const std::string &user_dir) {
    walk_state state;

    state.pending.push_back(
        engine::platform::file::join({.directory = user_dir, .name = "maps"}));

    state.pending.push_back(engine::platform::file::join(
        {.directory = user_dir, .name = "characters"}));

    while (!state.pending.empty()) {
        state.enumerating = std::move(state.pending.back());
        state.pending.pop_back();

        static_cast<void>(SDL_EnumerateDirectory(state.enumerating.c_str(),
                                                 walk_entry, &state));
    }

    std::ranges::sort(state.files);
    return state.files;
}

struct library_hit {
    engine::core::sha256_digest digest;
    std::string path;
};

/// What the hashing worker hands back to the main thread; the worker owns a
/// share of it, so a store destroyed while a file is still hashing leaks
/// nothing.
struct library_sink {
    std::mutex mutex;
    std::vector<library_hit> done;
    bool finished = false;
};
} // namespace

struct library_index::impl {
    std::string user_dir;
    std::shared_ptr<library_sink> sink = std::make_shared<library_sink>();
    std::unique_ptr<engine::core::task_pool> workers;

    /// Read by the worker between files, so leaving the room does not wait for
    /// a library that nobody will look at any more.
    std::atomic<bool> stop{false};

    /// Keyed by the digest bytes themselves: the query arrives as a digest, so
    /// a hex-keyed table would hex-encode every lookup just to compare the
    /// same 32 bytes as 64.
    std::map<engine::core::sha256_digest, std::string> by_digest;

    bool started = false;
    bool indexed = false;
};

library_index::library_index(const std::string &user_dir)
    : impl_(std::make_unique<impl>()) {
    impl_->user_dir = user_dir;
}

library_index::~library_index() {
    impl_->stop.store(true);
    impl_->workers.reset();
}

void library_index::start() {
    impl &api = *impl_;

    if (api.started) {
        return;
    }

    api.started = true;

    try {
        api.workers = std::make_unique<engine::core::task_pool>(1);
    } catch (const std::exception &) {
        api.indexed = true;
        return;
    }

    auto sink = api.sink;
    impl *state = &api;
    std::string user_dir = api.user_dir;
    std::vector<std::string> files = library_files(user_dir);

    const bool submitted = api.workers->submit({
        .work =
            [sink, state, user_dir, files = std::move(files)] {
                std::unique_ptr<engine::core::digest_memo> memo;

                // An unusable memo only costs time; the index must still
                // finish, or the room would wait for it before any download.
                try {
                    memo = std::make_unique<engine::core::digest_memo>(
                        memo_directory(user_dir));
                } catch (const std::exception &) {
                    memo = nullptr;
                }

                for (const std::string &path : files) {
                    if (state->stop.load()) {
                        break;
                    }

                    try {
                        const engine::core::sha256_digest digest =
                            memo != nullptr ? memo->digest(path)
                                            : engine::core::sha256_file(path);

                        const std::scoped_lock lock(sink->mutex);

                        sink->done.push_back({.digest = digest, .path = path});
                    } catch (const std::exception &error) {
                        // A file that will not hash stays out of the index so
                        // the next launch tries it again; its reason carries
                        // the path.
                        engine::core::log_warning(
                            engine::i18n::key::logUnexpectedError,
                            error.what());
                    }
                }

                const std::scoped_lock lock(sink->mutex);
                sink->finished = true;
            },
        .discard = {},
    });

    if (!submitted) {
        api.indexed = true;
    }
}

void library_index::pump() {
    impl &api = *impl_;
    std::vector<library_hit> done;
    bool finished = false;

    {
        const std::scoped_lock lock(api.sink->mutex);
        done.swap(api.sink->done);
        finished = api.sink->finished;
    }

    for (library_hit &hit : done) {
        api.by_digest.emplace(hit.digest, std::move(hit.path));
    }

    if (finished) {
        api.indexed = true;
    }

    if (api.workers != nullptr) {
        while (api.workers->poll()) {
        }
    }
}

bool library_index::ready() const { return impl_->indexed; }

std::string
library_index::find(const engine::core::sha256_digest &digest) const {
    const auto found = impl_->by_digest.find(digest);
    return found != impl_->by_digest.end() ? found->second : std::string{};
}
} // namespace manotete::game::data
