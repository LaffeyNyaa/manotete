#include "manotete/engine/video/android_muxer.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include <fcntl.h>
#include <media/NdkMediaMuxer.h>
#include <unistd.h>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/engine/video/pending_samples.h"

namespace manotete::engine::video::video_detail {
namespace {
constexpr std::size_t max_pending_bytes = std::size_t{32} * 1024 * 1024;

bool is_content_uri(const std::string &path) {
    return path.starts_with("content://");
}

/// Keeps the temporary names unique within one run, because two exports can
/// stamp the same clock tick.
struct temp_name_counter {
    unsigned next() { return counter.fetch_add(1); }

    std::atomic<unsigned> counter{0};
};

temp_name_counter &temp_names() {
    static temp_name_counter instance;
    return instance;
}

std::string make_temp_path() {
    const std::string directory = platform::pref_directory();

    if (directory.empty()) {
        return {};
    }

    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();

    const std::string name = "video-" + std::to_string(stamp) + "-" +
                             std::to_string(temp_names().next()) + ".mp4";

    return platform::file::join({.directory = directory, .name = name});
}
} // namespace

struct android_muxer::impl {
    AMediaMuxer *muxer = nullptr;
    ssize_t video_track = -1;
    ssize_t audio_track = -1;
    bool started = false;
    int fd = -1;
    pending_samples pending;
    std::string target;
    std::string temp;
    bool target_is_uri = false;

    ssize_t &track(bool video) { return video ? video_track : audio_track; }

    void release_muxer() {
        if (muxer == nullptr) {
            return;
        }

        if (started) {
            AMediaMuxer_stop(muxer);
            started = false;
        }

        AMediaMuxer_delete(muxer);
        muxer = nullptr;
    }

    void close_file() {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    }

    bool flush_pending() {
        const pending_tracks tracks{.video = video_track, .audio = audio_track};
        return flush_pending_samples(pending, muxer, tracks);
    }
};

android_muxer::android_muxer() : impl_(std::make_unique<impl>()) {}

android_muxer::~android_muxer() { abort(); }

bool android_muxer::open(const std::string &target) {
    impl_->target = target;
    impl_->target_is_uri = is_content_uri(target);
    impl_->temp = impl_->target_is_uri ? make_temp_path() : target;
    impl_->pending.limit = max_pending_bytes;

    if (impl_->temp.empty()) {
        abort();
        return false;
    }

    // The POSIX open signature carries its mode through a vararg tail; no
    // non-vararg spelling exists.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    impl_->fd = ::open(impl_->temp.c_str(), O_CREAT | O_RDWR | O_TRUNC, 0644);

    if (impl_->fd < 0) {
        abort();
        return false;
    }

    impl_->muxer = AMediaMuxer_new(impl_->fd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);

    if (impl_->muxer == nullptr) {
        abort();
        return false;
    }

    return true;
}

bool android_muxer::has_track(bool video) const {
    return impl_->track(video) >= 0;
}

bool android_muxer::add_track(bool video, AMediaFormat *format) {
    if (has_track(video)) {
        AMediaFormat_delete(format);
        return true;
    }

    if (impl_->muxer == nullptr) {
        AMediaFormat_delete(format);
        return false;
    }

    const ssize_t added = AMediaMuxer_addTrack(impl_->muxer, format);
    AMediaFormat_delete(format);

    if (added < 0) {
        return false;
    }

    impl_->track(video) = added;
    return true;
}

bool android_muxer::ensure_started(bool require_both) {
    if (impl_->started) {
        return true;
    }

    const bool has_video = impl_->video_track >= 0;
    const bool has_audio = impl_->audio_track >= 0;

    if ((require_both && (!has_video || !has_audio)) ||
        (!has_video && !has_audio)) {
        return true;
    }

    if (impl_->muxer == nullptr) {
        return false;
    }

    if (AMediaMuxer_start(impl_->muxer) != AMEDIA_OK) {
        return false;
    }

    impl_->started = true;

    return impl_->flush_pending();
}

bool android_muxer::started() const { return impl_->started; }

bool android_muxer::write(bool video, const std::uint8_t *data,
                          const AMediaCodecBufferInfo &info) {
    if (!impl_->started) {
        return append_pending_sample(impl_->pending, video, info, data);
    }

    const ssize_t track = impl_->track(video);

    if (track < 0) {
        return true;
    }

    return AMediaMuxer_writeSampleData(impl_->muxer,
                                       static_cast<std::size_t>(track), data,
                                       &info) == AMEDIA_OK;
}

bool android_muxer::finish() {
    if (!ensure_started(false) || !impl_->started) {
        abort();
        return false;
    }

    if (AMediaMuxer_stop(impl_->muxer) != AMEDIA_OK) {
        abort();
        return false;
    }

    impl_->started = false;

    const bool publish_uri = impl_->target_is_uri;

    impl_->release_muxer();
    impl_->close_file();

    if (!publish_uri) {
        impl_->temp.clear();
        return true;
    }

    if (!platform::file::copy_stream(
            {.source = impl_->temp, .destination = impl_->target})) {
        platform::file::remove(impl_->temp);
        impl_->temp.clear();
        return false;
    }

    platform::file::remove(impl_->temp);
    impl_->temp.clear();

    return true;
}

void android_muxer::abort() {
    impl_->release_muxer();
    impl_->close_file();

    if (!impl_->temp.empty()) {
        platform::file::remove(impl_->temp);
        impl_->temp.clear();
    }
}
} // namespace manotete::engine::video::video_detail
