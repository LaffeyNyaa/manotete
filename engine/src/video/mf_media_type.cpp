#include "manotete/engine/video/mf_media_type.h"

#include <memory>

#define NOMINMAX
#include <mfapi.h>
#include <mfidl.h>
#include <windows.h>

#include "manotete/engine/video/encoder_base.h"
#include "manotete/engine/video/mf_com_ptr.h"

namespace manotete::engine::video::video_detail {
namespace {
constexpr UINT32 audio_bits_per_sample = 16;
constexpr UINT32 audio_aac_bytes_per_second = 16'000;
constexpr UINT32 audio_aac_profile_level = 0x29;

struct mf_media_type_helpers {
    static void fill_video_type(IMFMediaType *type, const GUID &subtype,
                                const video_mode &mode) {
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        type->SetGUID(MF_MT_SUBTYPE, subtype);
        type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);

        MFSetAttributeSize(type, MF_MT_FRAME_SIZE,
                           static_cast<UINT32>(mode.width),
                           static_cast<UINT32>(mode.height));

        MFSetAttributeRatio(type, MF_MT_FRAME_RATE,
                            static_cast<UINT32>(mode.frame_rate), 1);

        MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    }
};
} // namespace

struct mf_media_type::impl {
    mf_com_ptr<IMFMediaType> type;

    bool create() { return SUCCEEDED(MFCreateMediaType(type.put())); }
};

mf_media_type::mf_media_type() : impl_(std::make_unique<impl>()) {}

mf_media_type::~mf_media_type() = default;

bool mf_media_type::create_video(const GUID &subtype, const video_mode &mode) {
    if (!impl_->create()) {
        return false;
    }

    mf_media_type_helpers::fill_video_type(impl_->type.get(), subtype, mode);
    return true;
}

bool mf_media_type::create_video_input(const video_mode &mode) {
    if (!create_video(MFVideoFormat_RGB32, mode)) {
        return false;
    }

    return set_uint32(MF_MT_DEFAULT_STRIDE,
                      static_cast<UINT32>(mode.width) * 4U);
}

bool mf_media_type::create_audio_output() {
    if (!impl_->create()) {
        return false;
    }

    impl_->type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    impl_->type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
    impl_->type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, audio_bits_per_sample);
    impl_->type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, encoder_audio_rate);
    impl_->type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, encoder_audio_channels);

    impl_->type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                           audio_aac_bytes_per_second);

    impl_->type->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0);

    impl_->type->SetUINT32(MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION,
                           audio_aac_profile_level);

    return true;
}

bool mf_media_type::create_audio_input() {
    if (!impl_->create()) {
        return false;
    }

    const UINT32 bytes_per_second =
        static_cast<UINT32>(encoder_audio_rate) * encoder_audio_bytes_per_frame;

    impl_->type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    impl_->type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    impl_->type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, audio_bits_per_sample);
    impl_->type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, encoder_audio_rate);
    impl_->type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, encoder_audio_channels);

    impl_->type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,
                           static_cast<UINT32>(encoder_audio_bytes_per_frame));

    impl_->type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, bytes_per_second);
    return true;
}

bool mf_media_type::set_uint32(REFGUID key, UINT32 value) {
    return impl_->type && SUCCEEDED(impl_->type->SetUINT32(key, value));
}

IMFMediaType *mf_media_type::get() const { return impl_->type.get(); }
} // namespace manotete::engine::video::video_detail
