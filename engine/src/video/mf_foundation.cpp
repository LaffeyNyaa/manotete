#include "manotete/engine/video/mf_foundation.h"

#include <memory>
#include <mutex>

#include <mfapi.h>
#include <windows.h>

namespace manotete::engine::video::video_detail {
struct mf_foundation::impl {
    /// Media Foundation needs COM on the calling thread, which is a worker
    /// thread the game creates and the encoder does not own.
    struct com_apartment {
        static com_apartment &instance() {
            thread_local com_apartment apartment;
            return apartment;
        }

        com_apartment()
            : result(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}

        ~com_apartment() {
            if (SUCCEEDED(result)) {
                CoUninitialize();
            }
        }

        com_apartment(const com_apartment &) = delete;
        com_apartment &operator=(const com_apartment &) = delete;
        com_apartment(com_apartment &&) = delete;
        com_apartment &operator=(com_apartment &&) = delete;

        [[nodiscard]] bool usable() const {
            return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE;
        }

        /// result caches the CoInitializeEx outcome so the destructor runs
        /// CoUninitialize exactly when init succeeded; nothing else may reseat
        /// it.
        HRESULT result;
    };

    std::once_flag start_flag;
    HRESULT start_status = E_FAIL;

    bool ready() {
        std::call_once(start_flag, [this] {
            start_status = MFStartup(MF_VERSION, MFSTARTUP_FULL);
        });

        return SUCCEEDED(start_status);
    }
};

mf_foundation &mf_foundation::instance() {
    static mf_foundation foundation;
    return foundation;
}

mf_foundation::mf_foundation() : impl_(std::make_unique<impl>()) {}

mf_foundation::~mf_foundation() = default;

bool mf_foundation::com_ready() {
    return impl::com_apartment::instance().usable();
}

bool mf_foundation::ready() const { return com_ready() && impl_->ready(); }
} // namespace manotete::engine::video::video_detail
