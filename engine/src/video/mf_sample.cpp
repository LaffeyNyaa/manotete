#include "manotete/engine/video/mf_sample.h"

#include <cstdint>
#include <memory>

#define NOMINMAX
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>

#include "manotete/engine/video/mf_com_ptr.h"

namespace manotete::engine::video::video_detail {
struct mf_sample::impl {
    mf_com_ptr<IMFMediaBuffer> buffer;
    mf_com_ptr<IMFSample> sample;
};

mf_sample::mf_sample() : impl_(std::make_unique<impl>()) {}

mf_sample::~mf_sample() = default;

bool mf_sample::lock(DWORD byte_count, BYTE *&data) {
    DWORD capacity = 0;

    if (FAILED(MFCreateMemoryBuffer(byte_count, impl_->buffer.put()))) {
        return false;
    }

    if (FAILED(impl_->buffer->Lock(&data, &capacity, nullptr))) {
        return false;
    }

    if (data == nullptr || capacity < byte_count) {
        impl_->buffer->Unlock();
        return false;
    }

    return true;
}

bool mf_sample::write(IMFSinkWriter *writer, const mf_sample_write &request) {
    if (FAILED(impl_->buffer->Unlock()) ||
        FAILED(impl_->buffer->SetCurrentLength(request.byte_count))) {
        return false;
    }

    if (FAILED(MFCreateSample(impl_->sample.put())) ||
        FAILED(impl_->sample->AddBuffer(impl_->buffer.get()))) {
        return false;
    }

    return SUCCEEDED(impl_->sample->SetSampleTime(request.start)) &&
           SUCCEEDED(impl_->sample->SetSampleDuration(request.duration)) &&
           SUCCEEDED(writer->WriteSample(request.stream, impl_->sample.get()));
}
} // namespace manotete::engine::video::video_detail
