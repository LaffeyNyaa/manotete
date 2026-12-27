#include "manotete/game/assets/cache.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/image.h"

namespace manotete::game::assets {
namespace {
/// One cached path's upload state: the texture in view, and how often it may
/// still be retried after a failed decode.
struct asset_entry {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    std::uint8_t attempts = 0;
    bool queued = false;
    std::uint64_t retry_ticks = 0;
    std::uint32_t serial = 0;
};

/// Hashes the entry key without copying it, so lookups take the view a caller
/// already holds.
struct path_hash {
    using is_transparent = void;

    std::size_t operator()(std::string_view path) const {
        return std::hash<std::string_view>{}(path);
    }
};

/// One decode handed to the worker pool: the path, the serial it was queued
/// under and the decoded image the worker fills in.
struct asset_job {
    std::string path;
    std::uint32_t serial = 0;
    engine::media::image image;
    bool ok = false;
};

using asset_job_ptr = std::shared_ptr<asset_job>;

constexpr int worker_count = 3;
constexpr std::size_t in_flight = 4;
constexpr std::uint32_t uploads_per_frame = 4;
constexpr std::uint64_t upload_budget_us = 4000;
constexpr std::uint8_t max_attempts = 3;
constexpr std::uint64_t retry_ms = 500;

bool queued_matches(const asset_entry *entry, const asset_job &job) {
    return entry != nullptr && entry->queued && entry->serial == job.serial;
}
} // namespace

struct cache::impl {
    engine::gpu::renderer *gpu = nullptr;

    std::unordered_map<std::string, asset_entry, path_hash, std::equal_to<>>
        entries;

    std::uint32_t serial_counter = 1;
    std::deque<asset_job_ptr> waiting;
    std::uint32_t in_flight = 0;
    std::mutex done_mutex;
    std::deque<asset_job_ptr> done;

    /// Paths that failed or were invalidated and may be retried later; pump
    /// walks only these instead of the whole cache every frame.
    std::vector<std::string> retry_paths;

    /// Declared last so it is destroyed first: the pool joins its workers while
    /// the mutex and queue they push into are still alive.
    std::unique_ptr<engine::core::task_pool> tasks;

    static bool retryable(const asset_entry &entry) {
        if (entry.queued || entry.attempts >= max_attempts) {
            return false;
        }

        return entry.attempts == 0 || SDL_GetTicks() >= entry.retry_ticks;
    }

    static void mark_failed(std::string_view path, asset_entry &entry) {
        ++entry.attempts;

        entry.retry_ticks =
            SDL_GetTicks() +
            (static_cast<std::uint64_t>(retry_ms) * entry.attempts);

        if (entry.attempts >= max_attempts) {
            engine::core::log_warning(engine::i18n::key::logImageLoadFailed,
                                      std::string(path).c_str(),
                                      SDL_GetError());
        }
    }

    static void decode_job(std::deque<asset_job_ptr> &done_queue,
                           std::mutex &done_mutex_ref,
                           const asset_job_ptr &job) {
        try {
            std::optional<engine::media::image> image =
                engine::media::image::load(job->path);

            if (image) {
                job->ok = true;
                job->image = std::move(*image);
                job->image.premultiply_alpha();
            }
        } catch (const std::exception &) {
            // The decode still owes one result, or the node it leaves
            // behind makes pump() take another job off the empty queue.
            job->ok = false;
        }

        std::scoped_lock lock(done_mutex_ref);

        done_queue.push_back(job);
    }

    [[nodiscard]] const asset_entry *find(std::string_view path) const {
        const auto found = entries.find(path);
        return found != entries.end() ? &found->second : nullptr;
    }

    asset_entry *find(std::string_view path) {
        const auto found = entries.find(path);
        return found != entries.end() ? &found->second : nullptr;
    }

    asset_entry &insert(std::string_view path) {
        const auto placed = entries.emplace(std::string(path), asset_entry{});
        asset_entry &entry = placed.first->second;
        entry.serial = serial_counter++;
        return entry;
    }

    void schedule_retry(std::string_view path) {
        for (const std::string &queued_path : retry_paths) {
            if (std::string_view{queued_path} == path) {
                return;
            }
        }

        retry_paths.emplace_back(path);
    }

    bool enqueue(std::string_view path, asset_entry &entry) {
        auto job = std::make_shared<asset_job>();
        job->path = std::string(path);
        job->serial = entry.serial;
        entry.queued = true;
        waiting.push_back(std::move(job));
        return true;
    }

    void finish(const asset_job &job) {
        asset_entry *entry = find(job.path);

        if (entry != nullptr && entry->queued && entry->serial == job.serial) {
            entry->queued = false;
            ++entry->serial;

            engine::gpu::texture_id texture = engine::gpu::texture_none;

            if (job.ok) {
                texture = gpu->texture_create_rgba8(
                    job.image.pixels.data(),
                    {.width = job.image.width, .height = job.image.height});
            }

            if (texture == engine::gpu::texture_none) {
                mark_failed(job.path, *entry);
                schedule_retry(job.path);
            } else {
                if (entry->texture != engine::gpu::texture_none) {
                    gpu->texture_destroy(entry->texture);
                }

                entry->texture = texture;
                entry->attempts = max_attempts;
            }
        }
    }
};

cache::cache(engine::gpu::renderer &gpu) : impl_(std::make_unique<impl>()) {
    impl_->gpu = &gpu;
    impl_->tasks = std::make_unique<engine::core::task_pool>(worker_count);
}

cache::~cache() { clear(); }

engine::gpu::texture_id cache::texture(std::string_view path) {
    if (path.empty()) {
        return engine::gpu::texture_none;
    }

    asset_entry *entry = impl_->find(path);

    if (entry == nullptr) {
        entry = &impl_->insert(path);
    }

    if (impl::retryable(*entry) && !impl_->enqueue(path, *entry)) {
        impl::mark_failed(path, *entry);
        impl_->schedule_retry(path);
    }

    return entry->texture;
}

void cache::prefetch(std::string_view path) { texture(path); }

void cache::pump() {
    const std::uint64_t started = SDL_GetPerformanceCounter();
    const std::uint64_t frequency = SDL_GetPerformanceFrequency();

    for (std::uint32_t index = 0; index < uploads_per_frame; ++index) {
        if (impl_->in_flight == 0) {
            break;
        }

        if (!impl_->tasks->poll()) {
            break;
        }

        --impl_->in_flight;

        asset_job_ptr job;

        {
            std::scoped_lock lock(impl_->done_mutex);
            job = std::move(impl_->done.front());
            impl_->done.pop_front();
        }

        impl_->finish(*job);

        const std::uint64_t elapsed =
            (SDL_GetPerformanceCounter() - started) * 1000000 / frequency;

        if (elapsed >= upload_budget_us) {
            break;
        }
    }

    while (!impl_->waiting.empty() && impl_->in_flight < in_flight) {
        asset_job_ptr job = std::move(impl_->waiting.front());
        impl_->waiting.pop_front();

        if (!queued_matches(impl_->find(job->path), *job)) {
            continue;
        }

        const bool submitted = impl_->tasks->submit({
            .work =
                [this, job] {
                    impl::decode_job(impl_->done, impl_->done_mutex, job);
                },
            .discard = [] {},
        });

        if (submitted) {
            ++impl_->in_flight;
            continue;
        }

        asset_entry *owner = impl_->find(job->path);

        if (queued_matches(owner, *job)) {
            owner->queued = false;
            impl::mark_failed(job->path, *owner);
            impl_->schedule_retry(job->path);
        }
    }

    std::vector<std::string> failed_retries;

    std::erase_if(impl_->retry_paths,
                  [this, &failed_retries](const std::string &path) {
                      asset_entry *entry = impl_->find(path);

                      if (entry == nullptr || entry->queued ||
                          entry->attempts >= max_attempts) {
                          return true;
                      }

                      if (SDL_GetTicks() < entry->retry_ticks) {
                          return false;
                      }

                      if (!impl_->enqueue(path, *entry)) {
                          impl::mark_failed(path, *entry);
                          failed_retries.push_back(path);
                      }

                      return true;
                  });

    for (const std::string &path : failed_retries) {
        impl_->schedule_retry(path);
    }
}

std::uint32_t cache::pending() const {
    const auto queued =
        std::ranges::count_if(impl_->waiting, [this](const asset_job_ptr &job) {
            const asset_entry *entry = impl_->find(job->path);

            return entry != nullptr && entry->queued &&
                   entry->serial == job->serial;
        });

    return impl_->in_flight + static_cast<std::uint32_t>(queued);
}

bool cache::loaded(std::string_view path) const {
    const auto found = impl_->entries.find(path);

    return found != impl_->entries.end() &&
           found->second.texture != engine::gpu::texture_none;
}

bool cache::settled(std::string_view path) const {
    const asset_entry *entry = impl_->find(path);

    if (entry == nullptr) {
        return true;
    }

    return entry->texture != engine::gpu::texture_none ||
           (!entry->queued && entry->attempts >= max_attempts);
}

void cache::invalidate(std::string_view path) {
    asset_entry *entry = impl_->find(path);

    if (entry == nullptr) {
        return;
    }

    entry->attempts = 0;
    entry->queued = false;
    entry->retry_ticks = 0;
    ++entry->serial;
    impl_->schedule_retry(path);
}

void cache::drop(std::string_view path) {
    const auto found = impl_->entries.find(path);

    if (found == impl_->entries.end()) {
        return;
    }

    if (found->second.texture != engine::gpu::texture_none) {
        impl_->gpu->texture_destroy(found->second.texture);
    }

    impl_->entries.erase(found);
}

void cache::clear() {
    std::ranges::for_each(impl_->entries, [this](const auto &placed) {
        const asset_entry &entry = placed.second;

        if (entry.texture != engine::gpu::texture_none) {
            impl_->gpu->texture_destroy(entry.texture);
        }
    });

    impl_->entries.clear();
    impl_->waiting.clear();
    impl_->retry_paths.clear();
}
} // namespace manotete::game::assets
