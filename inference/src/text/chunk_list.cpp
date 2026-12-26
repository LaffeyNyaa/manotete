#include "manotete/inference/text/chunk_list.h"

#include <cstddef>
#include <cstdint>

namespace manotete::inference::text::detail {
void chunk_list::push(std::uint64_t start, std::uint64_t end) {
    starts_.push_back(start);
    ends_.push_back(end);
}

std::size_t chunk_list::count() const { return starts_.size(); }

std::uint64_t chunk_list::start(std::size_t index) const {
    return starts_.at(index);
}

std::uint64_t chunk_list::end(std::size_t index) const {
    return ends_.at(index);
}
} // namespace manotete::inference::text::detail
