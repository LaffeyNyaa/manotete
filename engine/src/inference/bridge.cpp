#include "manotete/engine/inference/bridge.h"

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

#include "manotete/engine/core/digest_memo.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/log_forward.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/wav.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/inference/api.h"

namespace manotete::engine::inference {

namespace {

#if defined(_WIN32)
constexpr const char *inference_module = "manotete_inference.dll";
#else
constexpr const char *inference_module = "libmanotete_inference.so";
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

using create_fn = manotete_inference *(*)(const char *backbone_path,
                                          const char *mmproj_path,
                                          std::int32_t gpu_layers,
                                          bool (*cancelled)(void *), void *);

using create_translation_fn = manotete_inference *(*)(const char *model_path,
                                                      std::int32_t gpu_layers,
                                                      bool (*cancelled)(void *),
                                                      void *);

using destroy_fn = void (*)(manotete_inference *handle);

using synthesize_stream_fn =
    bool (*)(manotete_inference *handle, const char *text, const char *language,
             const void *speaker_data, std::size_t speaker_size,
             bool (*cancelled)(void *), void *cancelled_userdata,
             manotete_audio_chunk_callback on_chunk, void *chunk_userdata);

using prepare_speaker_fn = bool (*)(manotete_inference *handle,
                                    const void *speaker_data,
                                    std::size_t speaker_size,
                                    bool (*cancelled)(void *), void *);

using extract_speaker_fn = bool (*)(manotete_inference *handle,
                                    const void *speaker_data,
                                    std::size_t speaker_size,
                                    bool (*cancelled)(void *), void *,
                                    float **out_embedding,
                                    std::size_t *out_float_count);

using inject_speaker_fn = bool (*)(manotete_inference *handle,
                                   const float *embedding,
                                   std::size_t float_count,
                                   const void *speaker_data,
                                   std::size_t speaker_size);

using free_fn = void (*)(void *memory);

using load_translation_fn = bool (*)(manotete_inference *handle,
                                     const char *model_path,
                                     std::int32_t gpu_layers,
                                     bool (*cancelled)(void *), void *);

using unload_translation_fn = void (*)(manotete_inference *handle);

using translate_fn = bool (*)(manotete_inference *handle, const char *text,
                              const char *target_language,
                              const term_blob *terms, std::size_t term_count,
                              bool (*cancelled)(void *),
                              void *cancelled_userdata, char **out_text);

using set_log_fn = void (*)(manotete_log_callback callback, void *userdata);

void log_trampoline(void *, manotete_log_level level, manotete_log_stage stage,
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
    manotete_inference *handle = nullptr;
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

    /** Decodes the speaker sample once and hands it to `body`; a failed decode
        reports the caller's zero result without running `body`. */
    template <typename Body>
    auto with_waveform(const std::string &speaker_path, Body &&body) {
        std::vector<std::uint8_t> waveform;

        if (!speaker_waveform(waveform, speaker_path)) {
            return decltype(body(waveform)){};
        }

        return body(waveform);
    }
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
        waveform = media::wav_encode_mono16(voice.samples, voice.sample_rate);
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
        state->module, "manotete_inference_create_translation");

    state->destroy =
        load_function<destroy_fn>(state->module, "manotete_inference_destroy");

    state->free_memory =
        load_function<free_fn>(state->module, "manotete_inference_free");

    state->load_translation = load_function<load_translation_fn>(
        state->module, "manotete_inference_load_translation");

    state->unload_translation = load_function<unload_translation_fn>(
        state->module, "manotete_inference_unload_translation");

    state->translate = load_function<translate_fn>(
        state->module, "manotete_inference_translate");

    state->set_log =
        load_function<set_log_fn>(state->module, "manotete_inference_set_log");

    if (state->create_translation == nullptr || state->destroy == nullptr ||
        state->free_memory == nullptr || state->unload_translation == nullptr ||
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

    api.create =
        load_function<create_fn>(api.module, "manotete_inference_create");

    api.destroy =
        load_function<destroy_fn>(api.module, "manotete_inference_destroy");

    api.synthesize_stream = load_function<synthesize_stream_fn>(
        api.module, "manotete_inference_synthesize_stream");

    api.free_memory =
        load_function<free_fn>(api.module, "manotete_inference_free");

    api.prepare_speaker = load_function<prepare_speaker_fn>(
        api.module, "manotete_inference_prepare_speaker");

    api.extract_speaker = load_function<extract_speaker_fn>(
        api.module, "manotete_inference_extract_speaker");

    api.inject_speaker = load_function<inject_speaker_fn>(
        api.module, "manotete_inference_inject_speaker");

    api.load_translation = load_function<load_translation_fn>(
        api.module, "manotete_inference_load_translation");

    api.unload_translation = load_function<unload_translation_fn>(
        api.module, "manotete_inference_unload_translation");

    api.translate =
        load_function<translate_fn>(api.module, "manotete_inference_translate");

    api.set_log =
        load_function<set_log_fn>(api.module, "manotete_inference_set_log");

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

    return api.with_waveform(
        speaker_path, [&](const std::vector<std::uint8_t> &waveform) {
            return api.synthesize_stream(
                api.handle, text.c_str(), language.c_str(), waveform.data(),
                waveform.size(), cancel_trampoline, cancel_userdata(cancelled),
                chunk_trampoline, chunk_userdata(on_chunk));
        });
}

bool bridge::prepare_speaker(const std::string &speaker_path,
                             const std::function<bool()> &cancelled) {
    impl &api = *impl_;

    if (api.handle == nullptr || api.prepare_speaker == nullptr ||
        speaker_path.empty()) {
        return false;
    }

    return api.with_waveform(
        speaker_path, [&](const std::vector<std::uint8_t> &waveform) {
            return api.prepare_speaker(api.handle, waveform.data(),
                                       waveform.size(), cancel_trampoline,
                                       cancel_userdata(cancelled));
        });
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

    return api.with_waveform(
        speaker_path, [&](const std::vector<std::uint8_t> &waveform) {
            float *block = nullptr;
            std::size_t float_count = 0;

            if (!api.extract_speaker(api.handle, waveform.data(),
                                     waveform.size(), cancel_trampoline,
                                     cancel_userdata(cancelled), &block,
                                     &float_count)) {
                return false;
            }

            if (block == nullptr || float_count == 0) {
                api.free_memory(block);
                return false;
            }

            out_voice_print.assign(block, block + float_count);
            api.free_memory(block);
            return true;
        });
}

bool bridge::inject_speaker(const std::string &speaker_path,
                            const std::vector<float> &voice_print) {
    impl &api = *impl_;

    if (api.handle == nullptr || api.inject_speaker == nullptr ||
        speaker_path.empty() || voice_print.empty()) {
        return false;
    }

    return api.with_waveform(
        speaker_path, [&](const std::vector<std::uint8_t> &waveform) {
            return api.inject_speaker(api.handle, voice_print.data(),
                                      voice_print.size(), waveform.data(),
                                      waveform.size());
        });
}

std::optional<core::sha256_digest>
bridge::speaker_digest(const std::string &speaker_path) {
    impl &api = *impl_;

    if (speaker_path.empty()) {
        return std::nullopt;
    }

    return api.with_waveform(
        speaker_path, [&](const std::vector<std::uint8_t> &waveform) {
            return std::optional<core::sha256_digest>{
                core::sha256(waveform.data(), waveform.size())};
        });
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

} // namespace manotete::engine::inference
