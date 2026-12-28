#include "manotete/engine/platform/memory.h"

#include <charconv>
#include <cstddef>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace manotete::engine::platform {
namespace {
#if defined(__linux__) || defined(__ANDROID__)

class memory_status_reader {
  public:
    static std::optional<std::size_t> status_bytes(std::string_view field) {
        std::ifstream status("/proc/self/status");

        if (!status) {
            return std::nullopt;
        }

        std::string line;

        while (std::getline(status, line)) {
            if (!line.starts_with(field)) {
                continue;
            }

            const std::size_t digits = line.find_first_of("0123456789");

            const std::size_t end =
                line.find_first_not_of("0123456789", digits);

            if (digits == std::string::npos) {
                return std::nullopt;
            }

            std::size_t kibibytes = 0;

            const std::string_view text{line};

            const auto parsed = std::from_chars(
                text.begin() + static_cast<std::ptrdiff_t>(digits),
                end == std::string::npos
                    ? text.end()
                    : text.begin() + static_cast<std::ptrdiff_t>(end),
                kibibytes);

            if (parsed.ec != std::errc()) {
                return std::nullopt;
            }

            return kibibytes * 1024;
        }

        return std::nullopt;
    }
};

#endif
} // namespace

std::optional<std::size_t> resident_bytes() {
#if defined(__linux__) || defined(__ANDROID__)
    return memory_status_reader::status_bytes("VmRSS:");
#else
    return std::nullopt;
#endif
}

std::optional<std::size_t> peak_resident_bytes() {
#if defined(__linux__) || defined(__ANDROID__)
    return memory_status_reader::status_bytes("VmHWM:");
#else
    return std::nullopt;
#endif
}
} // namespace manotete::engine::platform
