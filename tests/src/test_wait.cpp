#include "manotete/tests/test_wait.h"

#include <thread>

namespace manotete::tests {
void test_wait::pump_until_idle(const std::function<bool()> &busy,
                                const std::function<void()> &pump,
                                std::chrono::seconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;

    while (busy() && std::chrono::steady_clock::now() < deadline) {
        pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    pump();
}
} // namespace manotete::tests
