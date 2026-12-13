#include "manotete/inference/api.h"

#include <cstdlib>
#include <exception>
#include <memory>
#include <utility>

#include "manotete/inference/cancel.h"
#include "manotete/inference/log.h"
#include "manotete/inference/session.h"

namespace {
/** Turns an escape from an exported entry point into the diagnostic its caller
    declares, so each boundary states only the stage codes that differ instead
    of carrying its own copy of the cancellation and failure clauses. */
template <typename result_type, typename body_type>
result_type guard_boundary(body_type &&body, manotete_log_stage cancelled_stage,
                           manotete_log_stage failed_stage,
                           result_type failure) {
    try {
        return std::forward<body_type>(body)();
    } catch (const manotete::inference::cancelled_error &) {
        manotete::inference::log_record(manotete_log_level::Info,
                                        cancelled_stage);

        return failure;
    } catch (const std::exception &) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        failed_stage);

        return failure;
    } catch (...) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        failed_stage);

        return failure;
    }
}

/** The same boundary for an entry point that never installs a cancellation
    check, whose cancellation escape has to stay an ordinary failure. */
template <typename result_type, typename body_type>
result_type guard_boundary(body_type &&body, manotete_log_stage failed_stage,
                           result_type failure) {
    try {
        return std::forward<body_type>(body)();
    } catch (const std::exception &) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        failed_stage);

        return failure;
    } catch (...) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        failed_stage);

        return failure;
    }
}
} // namespace

void manotete_inference_set_log(manotete_log_callback callback,
                                void *userdata) {
    manotete::inference::set_log_callback(callback, userdata);
}

void manotete_inference_destroy(manotete_inference *inference) {
    try {
        const std::unique_ptr<manotete_inference> session(inference);
    } catch (...) {
        manotete::inference::log_record(manotete_log_level::Warning,
                                        manotete_log_stage::GpuAttachError);
    }
}

// The dll hands malloc-ed buffers out through its C ABI, so this entry
// releases them across the module boundary.
// NOLINTNEXTLINE(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
void manotete_inference_free(void *memory) { std::free(memory); }
