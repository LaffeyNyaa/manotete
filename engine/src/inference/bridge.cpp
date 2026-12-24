#include "manotete/engine/inference/bridge.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <functional>
#include <memory>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/inference/log_forward.h"
#include "manotete/engine/inference/module_abi.h"
#include "manotete/inference/api.h"

namespace manotete::engine::inference {
namespace {
using detail::cancel_trampoline;
using detail::create_translation_fn;
using detail::destroy_fn;
using detail::free_fn;
using detail::inference_gpu_layers;
using detail::inference_module;
using detail::inference_translation;
using detail::load_translation_fn;
using detail::log_trampoline;
using detail::module_abi;
using detail::set_log_fn;
using detail::term_blob;
using detail::translate_fn;
using detail::unload_translation_fn;

struct bridge_helpers {
    template <typename function_type>
    static function_type load_function(SDL_SharedObject *module,
                                       std::string_view name) {
        // Every caller names an export with a literal, so the view always ends
        // at a terminator the loader can read.
        const SDL_FunctionPointer address =
            // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
            SDL_LoadFunction(module, name.data());

        // SDL hands the symbol back as a generic function pointer, so the
        // bitwise handle conversion is what carries it to the export's type.
        // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
        return std::bit_cast<function_type>(address);
    }
};
} // namespace

struct bridge::impl {
    std::string module_path;
    std::string translation_path;
    SDL_SharedObject *module = nullptr;
    create_translation_fn create_translation = nullptr;
    destroy_fn destroy = nullptr;
    free_fn free_memory = nullptr;
    load_translation_fn load_translation = nullptr;
    unload_translation_fn unload_translation = nullptr;
    translate_fn translate = nullptr;
    set_log_fn set_log = nullptr;
    manotete_inference *handle = nullptr;
    bool translation_loaded = false;

    impl() = default;
    ~impl();

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    void open_module();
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

/// @throws std::runtime_error on failure.
void bridge::impl::open_module() {
    module = SDL_LoadObject(module_path.c_str());

    if (module == nullptr) {
        throw std::runtime_error(
            std::string("failed to load the inference module: ") +
            SDL_GetError());
    }
}

bool bridge::translation_available() {
    return !module_abi::locate(inference_module).empty() &&
           !module_abi::locate(inference_translation).empty();
}

std::unique_ptr<bridge>
bridge::translation_only(const std::function<bool()> &cancelled) {
    auto state = std::make_unique<impl>();
    state->module_path = module_abi::locate(inference_module);
    state->translation_path = module_abi::locate(inference_translation);

    if (state->module_path.empty() || state->translation_path.empty()) {
        throw std::runtime_error(
            "inference module or translation model is missing");
    }

    state->open_module();

    state->create_translation =
        bridge_helpers::load_function<create_translation_fn>(
            state->module, "manotete_inference_create_translation");

    state->destroy = bridge_helpers::load_function<destroy_fn>(
        state->module, "manotete_inference_destroy");

    state->free_memory = bridge_helpers::load_function<free_fn>(
        state->module, "manotete_inference_free");

    state->load_translation =
        bridge_helpers::load_function<load_translation_fn>(
            state->module, "manotete_inference_load_translation");

    state->unload_translation =
        bridge_helpers::load_function<unload_translation_fn>(
            state->module, "manotete_inference_unload_translation");

    state->translate = bridge_helpers::load_function<translate_fn>(
        state->module, "manotete_inference_translate");

    state->set_log = bridge_helpers::load_function<set_log_fn>(
        state->module, "manotete_inference_set_log");

    if (state->create_translation == nullptr || state->destroy == nullptr ||
        state->free_memory == nullptr || state->unload_translation == nullptr ||
        state->translate == nullptr) {
        throw std::runtime_error("the inference module is missing exports");
    }

    if (state->set_log != nullptr) {
        state->set_log(log_trampoline, nullptr);
    }

    std::function<bool()> gate = cancelled;

    state->handle = state->create_translation(
        state->translation_path.c_str(), inference_gpu_layers,
        cancel_trampoline, module_abi::cancel_userdata(gate));

    if (state->handle == nullptr) {
        throw std::runtime_error("failed to create a translation session");
    }

    state->translation_loaded = true;

    return std::unique_ptr<bridge>(new bridge(std::move(state)));
}

bridge::bridge(std::unique_ptr<impl> state) : impl_(std::move(state)) {}

bridge::~bridge() = default;

bool bridge::load_translation(const std::function<bool()> &cancelled) {
    impl &api = *impl_;

    if (api.handle == nullptr || api.translation_path.empty()) {
        return false;
    }

    if (api.translation_loaded) {
        return true;
    }

    std::function<bool()> gate = cancelled;

    api.translation_loaded = api.load_translation(
        api.handle, api.translation_path.c_str(), inference_gpu_layers,
        cancel_trampoline, module_abi::cancel_userdata(gate));

    return api.translation_loaded;
}

bool bridge::translation_ready() const { return impl_->translation_loaded; }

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

        std::ranges::transform(
            std::span{terms, term_count}, abi_terms.begin(),
            [](const term &entry) {
                term_blob blob{};

                module_abi::copy_term_text(blob.source, entry.source);
                module_abi::copy_term_text(blob.target, entry.target);

                return blob;
            });
    }

    char *result = nullptr;
    std::function<bool()> gate = cancelled;

    if (!api.translate(api.handle, text.c_str(), target_language.c_str(),
                       abi_terms.data(), abi_terms.size(), cancel_trampoline,
                       module_abi::cancel_userdata(gate), &result)) {
        return false;
    }

    const auto release = [&api](char *buffer) {
        if (buffer != nullptr) {
            api.free_memory(buffer);
        }
    };

    const std::unique_ptr<char, decltype(release)> owned(result, release);

    if (owned != nullptr) {
        out_text = owned.get();
    } else {
        out_text.clear();
    }

    return true;
}
} // namespace manotete::engine::inference
