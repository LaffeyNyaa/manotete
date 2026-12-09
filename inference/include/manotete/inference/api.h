#pragma once

#include <cstddef>
#include <cstdint>

#if defined(_WIN32)
#define MANOTETE_INFERENCE_API __declspec(dllexport)
#else
#define MANOTETE_INFERENCE_API __attribute__((visibility("default")))
#endif

struct manotete_inference;

/** A phrase and the wording the game prefers instead of it. */
struct manotete_inference_term {
    char source[256];
    char target[256];
};

extern "C" {

/** How much a diagnostic record matters to the player. */
enum class manotete_log_level : std::int32_t { Info = 0, Warning, Error };

/** Identifies the record; the game maps it to the localized sentence it
    prints, together with the values and the text the record carries.
    `WaveDigest` packs peak then rms as two 32-bit floats in `third`, high word
    first. */
enum class manotete_log_stage : std::int32_t {
    ModelPathMissing = 0,
    GgufParsed,
    BackboneLoading,
    MmprojLoading,
    BackboneParsing,
    MmprojParsing,
    BackboneLayersLoaded,
    PredictorWeightsLoaded,
    DecoderWeightsLoaded,
    EncoderWeightsLoaded,
    WeightsLoaded,
    SpeechModelReady,
    ModelLoadingCancelled,
    ModelLoadingFailed,
    TranslationLoading,
    TranslationWeightsLoaded,
    TranslationGpuAttached,
    TranslationModelReady,
    TranslationLoadingCancelled,
    TranslationLoadingFailed,
    VramBudget,
    GpuAttached,
    GpuAttachFailed,
    GpuReserveFailed,
    GpuNotAttachable,
    GpuBudgetShort,
    GpuAdapterShort,
    GpuWeightsUnfit,
    GpuPrewarmFailed,
    GpuAttachError,
    Code2WavAttachError,
    WarmingUp,
    WarmedUp,
    WarmupFailed,
    SpeakerEmbeddingElapsed,
    Generated,
    WaveformDecoded,
    WaveDigest,
    SynthesisNoSamples,
    SynthesisBudgetReached,
    SynthesisCancelled,
    SynthesisFailed,
    SpeakerPrepareCancelled,
    SpeakerPrepareFailed,
    SpeakerExtractCancelled,
    SpeakerExtractFailed,
    SpeakerInjectFailed,
    TranslationCancelled,
    TranslationFailed,
    ArenaOverflow,
    DeviceLost,
    /** Appended error categories so earlier numeric codes keep their meaning.
     */
    TranslationRequestInvalid,
    TranslationGpuAttachFailed,
    GpuDeviceCreateFailed,
    Code2WavResetError,
};

/** Sink that receives one diagnostic record at a time. `stage` chooses the
    sentence the game prints; only the fields that sentence needs are filled.
    `text` carries a path or a model part name, never a sentence, and is null
    when unused. */
using manotete_log_callback = void (*)(void *userdata, manotete_log_level level,
                                       manotete_log_stage stage,
                                       std::int64_t first, std::int64_t second,
                                       std::int64_t third, const char *text);

/** Routes the module's diagnostic records to the game's log. Call it before
    manotete_inference_create; a null callback silences them. */
MANOTETE_INFERENCE_API void
manotete_inference_set_log(manotete_log_callback callback, void *userdata);

/** Loads the speech synthesis models. Returns nullptr when something fails or
    when `cancelled` reports true while they are still loading. */
MANOTETE_INFERENCE_API struct manotete_inference *manotete_inference_create(
    const char *backbone_path, const char *mmproj_path, std::int32_t gpu_layers,
    bool (*cancelled)(void *userdata), void *cancelled_userdata);

/** Destroys the session; accepts nullptr. The device is released last. */
MANOTETE_INFERENCE_API void
manotete_inference_destroy(struct manotete_inference *inference);

/** Synthesizes `text` in the voice carried by `speaker_data`, which must be a
    RIFF/WAVE file holding 16-bit signed mono samples. Returns false when
    cancelled or on failure. */
MANOTETE_INFERENCE_API bool manotete_inference_synthesize(
    struct manotete_inference *inference, const char *text,
    const char *language, const void *speaker_data, std::size_t speaker_size,
    bool (*cancelled)(void *userdata), void *cancelled_userdata,
    float **out_samples, std::size_t *out_frame_count,
    std::int32_t *out_sample_rate);

/** Receives one decoded chunk of manotete_inference_synthesize_stream. Samples
   are mono floats at `sample_rate` and stay valid only during the call. */
using manotete_audio_chunk_callback = void (*)(void *userdata,
                                               const float *samples,
                                               std::size_t frame_count,
                                               std::int32_t sample_rate);

/** Synthesizes `text` like manotete_inference_synthesize but hands the waveform
    over in chunks as they are decoded, so playback can start before the
    utterance is complete. Returns false when cancelled, on failure or when the
    result is incomplete. */
MANOTETE_INFERENCE_API bool manotete_inference_synthesize_stream(
    struct manotete_inference *inference, const char *text,
    const char *language, const void *speaker_data, std::size_t speaker_size,
    bool (*cancelled)(void *userdata), void *cancelled_userdata,
    manotete_audio_chunk_callback on_chunk, void *chunk_userdata);

/** Encodes the voice print carried by `speaker_data` into the module's cache
    without synthesizing any audio, so a later manotete_inference_synthesize
   with the very same samples skips the encoding. `speaker_data` must be a
   RIFF/WAVE file holding 16-bit signed mono samples. Returns false when
   cancelled or on failure. */
MANOTETE_INFERENCE_API bool manotete_inference_prepare_speaker(
    struct manotete_inference *inference, const void *speaker_data,
    std::size_t speaker_size, bool (*cancelled)(void *userdata),
    void *cancelled_userdata);

/** Reads the voice print computed from `speaker_data` and returns it as an
    array of `*out_float_count` floats allocated for manotete_inference_free, so
   the game can keep it on disk. `speaker_data` must be a RIFF/WAVE file holding
    16-bit signed mono samples. Returns false when cancelled or on failure. */
MANOTETE_INFERENCE_API bool manotete_inference_extract_speaker(
    struct manotete_inference *inference, const void *speaker_data,
    std::size_t speaker_size, bool (*cancelled)(void *userdata),
    void *cancelled_userdata, float **out_embedding,
    std::size_t *out_float_count);

/** Gives the module an already computed voice print, keyed by the
   `speaker_data` samples it was computed from, so a later
   manotete_inference_synthesize with those samples skips the encoding entirely.
   `speaker_data` must be a RIFF/WAVE file holding 16-bit signed mono samples.
   Returns false when the models are not loaded, the voice print has the wrong
   dimension or anything fails. */
MANOTETE_INFERENCE_API bool manotete_inference_inject_speaker(
    struct manotete_inference *inference, const float *embedding,
    std::size_t float_count, const void *speaker_data,
    std::size_t speaker_size);

/** Frees memory the module handed out, such as out_text or out_embedding. */
MANOTETE_INFERENCE_API void manotete_inference_free(void *memory);

/** Creates a session hosting only the translation model, for when speech goes
    through an online service. Returns nullptr when something fails or when
    `cancelled` reports true while it is still loading. */
MANOTETE_INFERENCE_API struct manotete_inference *
manotete_inference_create_translation(const char *model_path,
                                      std::int32_t gpu_layers,
                                      bool (*cancelled)(void *userdata),
                                      void *cancelled_userdata);

/**
 * Loads the translation model, keeping any already loaded speech synthesis
 * usable. Repeated calls while it is loaded succeed without reloading.
 * Returns false when something fails or when `cancelled` reports true while
 * it is still loading.
 */
MANOTETE_INFERENCE_API bool manotete_inference_load_translation(
    struct manotete_inference *inference, const char *model_path,
    std::int32_t gpu_layers, bool (*cancelled)(void *userdata),
    void *cancelled_userdata);

/** Releases the translation model while keeping speech synthesis usable. */
MANOTETE_INFERENCE_API void
manotete_inference_unload_translation(struct manotete_inference *inference);

/** Translates text into the given language, preferring the supplied terms. */
MANOTETE_INFERENCE_API bool manotete_inference_translate(
    struct manotete_inference *inference, const char *text,
    const char *target_language, const struct manotete_inference_term *terms,
    std::size_t term_count, bool (*cancelled)(void *userdata),
    void *cancelled_userdata, char **out_text);

/** Reports the free and total bytes of the inference adapter. */
MANOTETE_INFERENCE_API bool
manotete_inference_query_vram(std::size_t *out_free, std::size_t *out_total);

} // extern "C"
