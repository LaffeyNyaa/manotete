#include "manotete/game/ui/voice_preview.h"

#include <atomic>
#include <exception>
#include <memory>
#include <string>
#include <utility>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/media/audio.h"

namespace manotete::game::ui {
struct voice_preview::impl {
    /// One decode in flight; the worker keeps its own reference, so stopping
    /// the preview never frees a job that is still writing its clip.
    struct preview_decode {
        engine::media::clip clip;
        bool ok = false;
        std::atomic<bool> done{false};
    };

    engine::core::background_task_set decoders;
    std::shared_ptr<preview_decode> decode;
    engine::media::audio *audio = nullptr;
    std::string source;
    float remaining = 0.0F;
    bool audible = false;
    bool failure = false;
};

voice_preview::voice_preview() : impl_(std::make_unique<impl>()) {}

voice_preview::~voice_preview() { stop(); }

void voice_preview::play(engine::media::audio *audio, std::string source,
                         std::string path) {
    stop();

    if (path.empty()) {
        return;
    }

    auto job = std::make_shared<impl::preview_decode>();

    const bool started = impl_->decoders.start([job, path = std::move(path)] {
        try {
            job->clip = engine::media::decode(path);
            job->ok = job->clip.sample_rate > 0 && !job->clip.samples.empty();
        } catch (const std::exception &) {
            job->ok = false;
        } catch (...) {
            job->ok = false;
        }

        job->done.store(true, std::memory_order_release);
    });

    if (!started) {
        job->ok = false;
        job->done.store(true, std::memory_order_release);
    }

    impl_->decode = std::move(job);
    impl_->audio = audio;
    impl_->source = std::move(source);
}

void voice_preview::update(float delta) {
    impl_->decoders.reap();

    if (impl_->decode != nullptr &&
        impl_->decode->done.load(std::memory_order_acquire)) {
        const std::shared_ptr<impl::preview_decode> job =
            std::move(impl_->decode);

        if (job->ok && impl_->audio != nullptr) {
            impl_->audio->append_dry_voice(job->clip, impl_.get());

            impl_->remaining = static_cast<float>(job->clip.frame_count()) /
                               static_cast<float>(job->clip.sample_rate);

            impl_->audible = impl_->remaining > 0.0F;

            if (!impl_->audible) {
                impl_->source.clear();
                impl_->audio = nullptr;
            }
        } else {
            impl_->failure = !job->ok;
            impl_->source.clear();
            impl_->audio = nullptr;
        }
    }

    if (!impl_->audible) {
        return;
    }

    impl_->remaining -= delta;

    if (impl_->remaining > 0.0F) {
        return;
    }

    impl_->remaining = 0.0F;
    impl_->audible = false;
    impl_->source.clear();
    impl_->audio = nullptr;

    // The channel ends on its own; stopping it here would cut the tail, because
    // the device starts a dry voice a few buffers after the append returns.
}

void voice_preview::stop() {
    impl_->decoders.reap();

    if (impl_->audio != nullptr && impl_->audible) {
        impl_->audio->stop_voices(impl_.get());
    }

    impl_->decode.reset();
    impl_->audio = nullptr;
    impl_->source.clear();
    impl_->remaining = 0.0F;
    impl_->audible = false;
    impl_->failure = false;
}

bool voice_preview::active() const {
    return impl_->decode != nullptr || impl_->audible;
}

const std::string &voice_preview::source() const { return impl_->source; }

bool voice_preview::failed() {
    const bool failure = impl_->failure;
    impl_->failure = false;
    return failure;
}
} // namespace manotete::game::ui
