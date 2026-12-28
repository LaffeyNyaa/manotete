#ifndef MANOTETE_TESTS_TEST_WAIT_H
#define MANOTETE_TESTS_TEST_WAIT_H

#include <chrono>
#include <functional>

namespace manotete::tests {
/// Waits for a worker driven from the test thread.
class test_wait {
  public:
    /// Pumps `pump` until `busy` turns false or `timeout` elapses.
    static void pump_until_idle(const std::function<bool()> &busy,
                                const std::function<void()> &pump,
                                std::chrono::seconds timeout);
};
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_WAIT_H
