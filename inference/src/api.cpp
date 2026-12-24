#include "manotete/inference/api.h"

#include <cstdlib>
#include <memory>

#include "manotete/inference/log_sink.h"
#include "manotete/inference/session.h"

void manotete_inference_set_log(manotete_log_callback callback,
                                void *userdata) {
    manotete::inference::log_sink::install(callback, userdata);
}

void manotete_inference_destroy(manotete_inference *inference) {
    try {
        const std::unique_ptr<manotete_inference> session(inference);
    } catch (...) {
        manotete::inference::log_sink::record(
            manotete_log_level::Warning, manotete_log_stage::GpuAttachError);
    }
}

// The dll hands malloc-ed buffers out through its C ABI, so this entry
// releases them across the module boundary.
// NOLINTNEXTLINE(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
void manotete_inference_free(void *memory) { std::free(memory); }
