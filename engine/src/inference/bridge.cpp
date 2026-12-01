#include "mano/engine/inference/bridge.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/digest_memo.h"
#include "mano/engine/core/log.h"
#include "mano/engine/core/sha256.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/platform/file.h"
#include "mano/engine/platform/paths.h"
#include "mano/inference/api.h"

#include "mano/engine/inference/log_forward.h"

namespace mano::engine::inference {

namespace {

#if defined(_WIN32)
constexpr const char *inference_module = "mano_inference.dll";
#else
constexpr const char *inference_module = "libmano_inference.so";
#endif

constexpr const char *inference_backbone =
    "models/Qwen3-TTS-12Hz-0.6B-Base-Q4_K_M.gguf";

constexpr const char *inference_mmproj =
    "models/mmproj-Qwen3-TTS-12Hz-0.6B-Base-Q4_K_M.gguf";

constexpr const char *inference_translation = "models/Hy-MT2-1.8B-Q4_K_M.gguf";
constexpr std::int32_t inference_gpu_layers = -1;

constexpr std::size_t speaker_cache_capacity = 6;

struct term_blob {
    char source[256];
    char target[256];
};

static_assert(sizeof(term_blob) == 512);

struct speaker_entry {
    std::string path;
    std::vector<std::uint8_t> waveform;
};

void copy_term_text(char (&destination)[256], const std::string &text) {
    const std::size_t length = std::min(text.size(), sizeof(destination) - 1);
    std::memcpy(destination, text.data(), length);
    destination[length] = '\0';
}

using create_fn = mano_inference *(*)(const char *backbone_path,
                                      const char *mmproj_path,
                                      std::int32_t gpu_layers,
                                      bool (*cancelled)(void *), void *);

using create_translation_fn = mano_inference *(*)(const char *model_path,
                                                  std::int32_t gpu_layers,
                                                  bool (*cancelled)(void *),
                                                  void *);

using destroy_fn = void (*)(mano_inference *handle);

using synthesize_stream_fn =
    bool (*)(mano_inference *handle, const char *text, const char *language,
             const void *speaker_data, std::size_t speaker_size,
             bool (*cancelled)(void *), void *cancelled_userdata,
             mano_audio_chunk_callback on_chunk, void *chunk_userdata);

using prepare_speaker_fn = bool (*)(mano_inference *handle,
                                    const void *speaker_data,
                                    std::size_t speaker_size,
                                    bool (*cancelled)(void *), void *);

using extract_speaker_fn = bool (*)(mano_inference *handle,
                                    const void *speaker_data,
                                    std::size_t speaker_size,
                                    bool (*cancelled)(void *), void *,
                                    float **out_embedding,
                                    std::size_t *out_float_count);

using inject_speaker_fn = bool (*)(mano_inference *handle,
                                   const float *embedding,
                                   std::size_t float_count,
                                   const void *speaker_data,
                                   std::size_t speaker_size);

using free_fn = void (*)(void *memory);

using load_translation_fn = bool (*)(mano_inference *handle,
                                     const char *model_path,
                                     std::int32_t gpu_layers,
                                     bool (*cancelled)(void *), void *);

using unload_translation_fn = void (*)(mano_inference *handle);

using translate_fn = bool (*)(mano_inference *handle, const char *text,
                              const char *target_language,
                              const term_blob *terms, std::size_t term_count,
                              bool (*cancelled)(void *),
                              void *cancelled_userdata, char **out_text);

using set_log_fn = void (*)(mano_log_callback callback, void *userdata);

void log_trampoline(void *, mano_log_level level, mano_log_stage stage,
                    std::int64_t first, std::int64_t second, std::int64_t third,
                    const char *text) {
    forward_log(level, stage, first, second, third, text);
}

bool cancel_trampoline(void *userdata) {
    const auto *cancelled =
        static_cast<const std::function<bool()> *>(userdata);

    return cancelled != nullptr ? (*cancelled)() : false;
}

void *cancel_userdata(const std::function<bool()> &cancelled) {
    return const_cast<std::function<bool()> *>(&cancelled);
}

using chunk_handler =
    std::function<void(const float *, std::size_t, std::int32_t)>;

void chunk_trampoline(void *userdata, const float *samples,
                      std::size_t frame_count, std::int32_t sample_rate) {
    const auto *on_chunk = static_cast<const chunk_handler *>(userdata);

    if (on_chunk != nullptr) {
        (*on_chunk)(samples, frame_count, sample_rate);
    }
}

void *chunk_userdata(const chunk_handler &on_chunk) {
    return const_cast<chunk_handler *>(&on_chunk);
}

void put_u32(std::uint8_t *cursor, std::uint32_t value) {
    cursor[0] = static_cast<std::uint8_t>(value & 0xFFU);
    cursor[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
    cursor[2] = static_cast<std::uint8_t>((value >> 16) & 0xFFU);
    cursor[3] = static_cast<std::uint8_t>((value >> 24) & 0xFFU);
}

void put_u16(std::uint8_t *cursor, std::uint16_t value) {
    cursor[0] = static_cast<std::uint8_t>(value & 0xFFU);
    cursor[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
}

std::vector<std::uint8_t> build_wave(const std::vector<float> &samples,
                                     std::int32_t rate) {
    const std::uint32_t data_size =
        static_cast<std::uint32_t>(samples.size() * sizeof(std::int16_t));

    const std::uint32_t padded_size = (data_size + 1U) & ~1U;

    std::vector<std::uint8_t> wave(44 + padded_size, 0);
    std::uint8_t *header = wave.data();

    std::memcpy(header, "RIFF", 4);
    put_u32(header + 4, 36U + padded_size);
    std::memcpy(header + 8, "WAVE", 4);
    std::memcpy(header + 12, "fmt ", 4);
    put_u32(header + 16, 16);
    put_u16(header + 20, 1);
    put_u16(header + 22, 1);

    const std::uint32_t sample_rate = static_cast<std::uint32_t>(rate);
    put_u32(header + 24, sample_rate);
    put_u32(header + 28, sample_rate * 2U);
    put_u16(header + 32, 2);
    put_u16(header + 34, 16);
    std::memcpy(header + 36, "data", 4);
    put_u32(header + 40, data_size);

    std::int16_t *pcm = reinterpret_cast<std::int16_t *>(header + 44);

    for (std::size_t index = 0; index < samples.size(); ++index) {
        const float value = std::clamp(samples[index], -1.0f, 1.0f);
        pcm[index] = static_cast<std::int16_t>(value * 32767.0f);
    }

    return wave;
}

std::string locate(const char *relative) {
    const char *base = SDL_GetBasePath();

    if (base == nullptr) {
        return {};
    }

    const std::string candidate = platform::file::join(base, relative);

    if (!platform::file::exists(candidate)) {
        return {};
    }

    return candidate;
}

std::string digest_memo_directory() {
    const std::string user = platform::pref_directory();

    if (user.empty()) {
        return {};
    }

    return platform::file::join(user, "cache/digests");
}

template <typename Fn>
Fn load_function(SDL_SharedObject *module, const char *name) {
    SDL_FunctionPointer address = SDL_LoadFunction(module, name);
    Fn fn = nullptr;
    static_assert(sizeof(fn) == sizeof(address));
    std::memcpy(&fn, &address, sizeof(fn));
    return fn;
}

} // namespace

struct bridge::impl {
    std::string module_path;
    std::string backbone_path;
    std::string mmproj_path;
    std::string translation_path;
    SDL_SharedObject *module = nullptr;
    create_fn create = nullptr;
    create_translation_fn create_translation = nullptr;
    destroy_fn destroy = nullptr;
    synthesize_stream_fn synthesize_stream = nullptr;
    prepare_speaker_fn prepare_speaker = nullptr;
    extract_speaker_fn extract_speaker = nullptr;
    inject_speaker_fn inject_speaker = nullptr;
    free_fn free_memory = nullptr;
    load_translation_fn load_translation = nullptr;
    unload_translation_fn unload_translation = nullptr;
    translate_fn translate = nullptr;
    set_log_fn set_log = nullptr;
    mano_inference *handle = nullptr;
    bool translation_loaded = false;
    std::mutex cache_lock;
    std::deque<speaker_entry> speaker_cache;
    std::optional<core::sha256_digest> encoder_digest;
    bool encoder_digest_probed = false;
    std::unique_ptr<core::digest_memo> digests;

    ~impl();

    void open_digests();

    void open_module();

    bool speaker_waveform(std::vector<std::uint8_t> &out,
                          const std::string &path);
};

bridge::impl::~impl() {
    if (handle != nullptr) {
        if (translation_loaded) {
            unload_translation(handle);
        }

        destroy(handle);
    }

    if (module != nullptr) {
        SDL_UnloadObject(module);
    }
}

void bridge::impl::open_digests() {
    const std::string directory = digest_memo_directory();

    if (!directory.empty()) {
        digests = std::make_unique<core::digest_memo>(directory);
    }
}

void bridge::impl::open_module() {
    module = SDL_LoadObject(module_path.c_str());

    if (module == nullptr) {
        throw std::runtime_error(
            std::string("failed to load the inference module: ") +
            SDL_GetError());
    }
}

bool bridge::impl::speaker_waveform(std::vector<std::uint8_t> &out,
                                    const std::string &path) {
    {
        std::lock_guard<std::mutex> lock(cache_lock);

        for (const speaker_entry &entry : speaker_cache) {
            if (entry.path == path) {
                out = entry.waveform;
                return true;
            }
        }
    }

    std::vector<std::uint8_t> waveform;

    try {
        const media::clip voice = media::decode(path, 0);
        waveform = build_wave(voice.samples, voice.sample_rate);
    } catch (const std::exception &) {
        core::log_warning(i18n::key::logVoiceSampleReadFailed, path.c_str());
        return false;
    }

    if (waveform.size() <= 44) {
        core::log_warning(i18n::key::logVoiceSampleReadFailed, path.c_str());
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(cache_lock);
        speaker_cache.push_back({path, waveform});

        while (speaker_cache.size() > speaker_cache_capacity) {
            speaker_cache.pop_front();
        }
    }

    out = std::move(waveform);
    return true;
}

bool bridge::available() {
    return !locate(inference_module).empty() &&
           !locate(inference_backbone).empty() &&
           !locate(inference_mmproj).empty();
}

bool bridge::translation_available() {
    return !locate(inference_module).empty() &&
           !locate(inference_translation).empty();
}

std::unique_ptr<bridge>
bridge::translation_only(const std::function<bool()> &cancelled) {
    auto state = std::make_unique<impl>();
    state->module_path = locate(inference_module);
    state->translation_path = locate(inference_translation);

    if (state->module_path.empty() || state->translation_path.empty()) {
        throw std::runtime_error(
            "inference module or translation model is missing");
    }

    state->open_digests();
    state->open_module();

    state->create_translation = load_function<create_translation_fn>(
        state->module, "mano_inference_create_translation");

    state->destroy =
        load_function<destroy_fn>(state->module, "mano_inference_destroy");

    state->free_memory =
        load_function<free_fn>(state->module, "mano_inference_free");

    state->load_translation = load_function<load_translation_fn>(
        state->module, "mano_inference_load_translation");

    state->unload_translation = load_function<unload_translation_fn>(
        state->module, "mano_inference_unload_translation");

    state->translate =
        load_function<translate_fn>(state->module, "mano_inference_translate");

    state->set_log =
        load_function<set_log_fn>(state->module, "mano_inference_set_log");

    if (state->create_translation == nullptr || state->destroy == nullptr ||
        state->translate == nullptr) {
        throw std::runtime_error("the inference module is missing exports");
    }

    if (state->set_log != nullptr) {
        state->set_log(log_trampoline, nullptr);
    }

    state->handle = state->create_translation(
        state->translation_path.c_str(), inference_gpu_layers,
        cancel_trampoline, cancel_userdata(cancelled));

    if (state->handle == nullptr) {
        throw std::runtime_error("failed to create a translation session");
    }

    state->translation_loaded = true;

    return std::unique_ptr<bridge>(new bridge(std::move(state)));
}

bridge::bridge(std::unique_ptr<impl> state) : impl_(std::move(state)) {}

bridge::bridge() : impl_(std::make_unique<impl>()) {
    impl &api = *impl_;
    api.module_path = locate(inference_module);
    api.backbone_path = locate(inference_backbone);
    api.mmproj_path = locate(inference_mmproj);
    api.translation_path = locate(inference_translation);

    if (api.module_path.empty() || api.backbone_path.empty() ||
        api.mmproj_path.empty()) {
        throw std::runtime_error("inference module or models are missing");
    }

    api.open_digests();
    api.open_module();

    api.create = load_function<create_fn>(api.module, "mano_inference_create");

    api.destroy =
        load_function<destroy_fn>(api.module, "mano_inference_destroy");

    api.synthesize_stream = load_function<synthesize_stream_fn>(
        api.module, "mano_inference_synthesize_stream");

    api.free_memory = load_function<free_fn>(api.module, "mano_inference_free");

    api.prepare_speaker = load_function<prepare_speaker_fn>(
        api.module, "mano_inference_prepare_speaker");

    api.extract_speaker = load_function<extract_speaker_fn>(
        api.module, "mano_inference_extract_speaker");

    api.inject_speaker = load_function<inject_speaker_fn>(
        api.module, "mano_inference_inject_speaker");

    api.load_translation = load_function<load_translation_fn>(
        api.module, "mano_inference_load_translation");

    api.unload_translation = load_function<unload_translation_fn>(
        api.module, "mano_inference_unload_translation");

    api.translate =
        load_function<translate_fn>(api.module, "mano_inference_translate");

    api.set_log =
        load_function<set_log_fn>(api.module, "mano_inference_set_log");

    if (api.create == nullptr || api.destroy == nullptr ||
        api.synthesize_stream == nullptr || api.free_memory == nullptr ||
        api.load_translation == nullptr || api.unload_translation == nullptr ||
        api.translate == nullptr) {
        throw std::runtime_error("the inference module is missing exports");
    }

    if (api.set_log != nullptr) {
        api.set_log(log_trampoline, nullptr);
    }
}

bridge::~bridge() = default;

bool bridge::load_model(const std::function<bool()> &cancelled) {
    impl &api = *impl_;

    if (api.handle != nullptr) {
        return true;
    }

    if (api.create == nullptr) {
        return false;
    }

    api.handle = api.create(api.backbone_path.c_str(), api.mmproj_path.c_str(),
                            inference_gpu_layers, cancel_trampoline,
                            cancel_userdata(cancelled));

    return api.handle != nullptr;
}

bool bridge::load_translation(const std::function<bool()> &cancelled) {
    impl &api = *impl_;

    if (api.handle == nullptr || api.translation_path.empty()) {
        return false;
    }

    if (api.translation_loaded) {
        return true;
    }

    api.translation_loaded = api.load_translation(
        api.handle, api.translation_path.c_str(), inference_gpu_layers,
        cancel_trampoline, cancel_userdata(cancelled));

    return api.translation_loaded;
}

bool bridge::translation_ready() const { return impl_->translation_loaded; }

bool bridge::synthesize_stream(
    const std::string &text, const std::string &language,
    const std::string &speaker_path, const std::function<bool()> &cancelled,
    const std::function<void(const float *, std::size_t, std::int32_t)>
        &on_chunk) {
    impl &api = *impl_;

    if (api.handle == nullptr || api.synthesize_stream == nullptr ||
        speaker_path.empty()) {
        return false;
    }

    std::vector<std::uint8_t> waveform;

    if (!api.speaker_waveform(waveform, speaker_path)) {
        return false;
    }

    return api.synthesize_stream(api.handle, text.c_str(), language.c_str(),
                                 waveform.data(), waveform.size(),
                                 cancel_trampoline, cancel_userdata(cancelled),
                                 chunk_trampoline, chunk_userdata(on_chunk));
}

bool bridge::prepare_speaker(const std::string &speaker_path,
                             const std::function<bool()> &cancelled) {
    impl &api = *impl_;

    if (api.handle == nullptr || api.prepare_speaker == nullptr ||
        speaker_path.empty()) {
        return false;
    }

    std::vector<std::uint8_t> waveform;

    if (!api.speaker_waveform(waveform, speaker_path)) {
        return false;
    }

    return api.prepare_speaker(api.handle, waveform.data(), waveform.size(),
                               cancel_trampoline, cancel_userdata(cancelled));
}

bool bridge::voice_print_transferable() const {
    const impl &api = *impl_;

    return api.extract_speaker != nullptr && api.inject_speaker != nullptr;
}

bool bridge::extract_speaker(const std::string &speaker_path,
                             const std::function<bool()> &cancelled,
                             std::vector<float> &out_voice_print) {
    impl &api = *impl_;

    if (api.handle == nullptr || api.extract_speaker == nullptr ||
        speaker_path.empty()) {
        return false;
    }

    std::vector<std::uint8_t> waveform;

    if (!api.speaker_waveform(waveform, speaker_path)) {
        return false;
    }

    float *block = nullptr;
    std::size_t float_count = 0;

    if (!api.extract_speaker(api.handle, waveform.data(), waveform.size(),
                             cancel_trampoline, cancel_userdata(cancelled),
                             &block, &float_count)) {
        return false;
    }

    if (block == nullptr || float_count == 0) {
        api.free_memory(block);
        return false;
    }

    out_voice_print.assign(block, block + float_count);
    api.free_memory(block);
    return true;
}

bool bridge::inject_speaker(const std::string &speaker_path,
                            const std::vector<float> &voice_print) {
    impl &api = *impl_;

    if (api.handle == nullptr || api.inject_speaker == nullptr ||
        speaker_path.empty() || voice_print.empty()) {
        return false;
    }

    std::vector<std::uint8_t> waveform;

    if (!api.speaker_waveform(waveform, speaker_path)) {
        return false;
    }

    return api.inject_speaker(api.handle, voice_print.data(),
                              voice_print.size(), waveform.data(),
                              waveform.size());
}

std::optional<core::sha256_digest>
bridge::speaker_digest(const std::string &speaker_path) {
    impl &api = *impl_;

    if (speaker_path.empty()) {
        return std::nullopt;
    }

    std::vector<std::uint8_t> waveform;

    if (!api.speaker_waveform(waveform, speaker_path)) {
        return std::nullopt;
    }

    return core::sha256(waveform.data(), waveform.size());
}

std::optional<core::sha256_digest> bridge::model_digest() {
    impl &api = *impl_;

    if (api.encoder_digest_probed) {
        return api.encoder_digest;
    }

    api.encoder_digest_probed = true;

    if (api.mmproj_path.empty()) {
        return std::nullopt;
    }

    try {
        api.encoder_digest = api.digests != nullptr
                                 ? api.digests->digest(api.mmproj_path)
                                 : core::sha256_file(api.mmproj_path);
    } catch (const std::exception &) {
        api.encoder_digest = std::nullopt;
    }

    return api.encoder_digest;
}

bool bridge::translate(const std::string &text,
                       const std::string &target_language, const term *terms,
                       std::size_t term_count,
                       const std::function<bool()> &cancelled,
                       std::string &out_text) {
    impl &api = *impl_;

    if (!api.translation_loaded || target_language.empty()) {
        return false;
    }

    std::vector<term_blob> abi_terms;

    if (terms != nullptr && term_count > 0) {
        abi_terms.resize(term_count);

        for (std::size_t index = 0; index < term_count; ++index) {
            copy_term_text(abi_terms[index].source, terms[index].source);
            copy_term_text(abi_terms[index].target, terms[index].target);
        }
    }

    char *result = nullptr;

    if (!api.translate(api.handle, text.c_str(), target_language.c_str(),
                       abi_terms.data(), abi_terms.size(), cancel_trampoline,
                       cancel_userdata(cancelled), &result)) {
        return false;
    }

    if (result != nullptr) {
        out_text = result;
        api.free_memory(result);
    } else {
        out_text.clear();
    }

    return true;
}

} // namespace mano::engine::inference
