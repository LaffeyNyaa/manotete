#include "manotete/engine/ui/text_prebaker.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/glyph_key.h"

namespace manotete::engine::ui {
namespace {
/// One glyph a prebake worker was asked to rasterize.
struct bake_request {
    font_face face = font_face::Body;
    std::uint32_t codepoint = 0;
};

/// A failed free type setup still has to advance the queue, otherwise the
/// caller would wait forever for a glyph that can never arrive.
baked_glyph unusable_glyph(const bake_request &request) {
    baked_glyph result;

    result.face = request.face;
    result.codepoint = request.codepoint;
    result.advance = 0.5F;

    return result;
}
} // namespace

struct text_prebaker::impl {
    std::vector<std::thread> workers;
    std::shared_ptr<const font_set> fonts;
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::deque<bake_request> requests;
    std::deque<baked_glyph> results;
    std::unordered_set<std::uint64_t> queued;
    bool stopping = false;

    impl() = default;

    /// Joining here rather than in the text_prebaker destructor is what makes a
    /// constructor that throws after starting some workers safe.
    ~impl() { stop(); }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    void run() {
        std::unique_ptr<text_rasterizer> rasterizer;

        try {
            rasterizer = std::make_unique<text_rasterizer>(fonts);
        } catch (const std::exception &) {
            rasterizer = nullptr;
        }

        while (true) {
            bake_request next;

            {
                std::unique_lock<std::mutex> lock(mutex);

                wake.wait(lock,
                          [this] { return stopping || !requests.empty(); });

                if (requests.empty()) {
                    return;
                }

                next = requests.front();
                requests.pop_front();
            }

            baked_glyph baked;

            if (rasterizer == nullptr) {
                baked = unusable_glyph(next);
            } else {
                try {
                    rasterizer->bake(next.face, next.codepoint, baked);
                } catch (const std::exception &) {
                    baked = unusable_glyph(next);
                }
            }

            {
                std::scoped_lock lock(mutex);
                queued.erase(glyph_key(next.face, next.codepoint));
            }

            try {
                std::scoped_lock lock(mutex);
                results.push_back(std::move(baked));
            } catch (const std::exception &error) {
                core::log_error(i18n::key::logQueuedTaskFailed, error.what());
            } catch (...) {
                core::log_error(i18n::key::logQueuedTaskFailedUnknown);
            }
        }
    }

    /// @throws std::system_error on failure.
    void stop() {
        {
            std::scoped_lock lock(mutex);
            stopping = true;
        }

        wake.notify_all();

        for (std::thread &worker : workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }

        workers.clear();
    }
};

text_prebaker::text_prebaker(int worker_count,
                             std::shared_ptr<const font_set> fonts)
    : impl_(std::make_unique<impl>()) {
    const int count = worker_count < 1 ? 1 : worker_count;

    impl_->fonts = std::move(fonts);

    for (int index = 0; index < count; ++index) {
        impl_->workers.emplace_back([state = impl_.get()] { state->run(); });
    }
}

text_prebaker::~text_prebaker() = default;

void text_prebaker::request(font_face face, std::uint32_t codepoint) {
    {
        std::scoped_lock lock(impl_->mutex);

        if (!impl_->queued.insert(glyph_key(face, codepoint)).second) {
            return;
        }

        impl_->requests.push_back(
            bake_request{.face = face, .codepoint = codepoint});
    }

    impl_->wake.notify_one();
}

std::optional<baked_glyph> text_prebaker::take() {
    std::scoped_lock lock(impl_->mutex);

    if (impl_->results.empty()) {
        return std::nullopt;
    }

    std::optional<baked_glyph> result{std::move(impl_->results.front())};
    impl_->results.pop_front();

    return result;
}
} // namespace manotete::engine::ui
