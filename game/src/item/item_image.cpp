#include "manotete/game/item/item_image.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/engine/media/image.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/item/item.h"

namespace manotete::game::item {
namespace {
constexpr std::size_t webp_header_bytes = 12;
constexpr int max_webp_edge = 16383;
constexpr float output_quality = 85.0F;

bool is_webp_file(const std::string &path) {
    std::array<std::uint8_t, webp_header_bytes> header{};

    if (!engine::platform::file::file_io::read_range(path, 0U, header.data(),
                                                     header.size())) {
        return false;
    }

    return header.at(0) == 'R' && header.at(1) == 'I' && header.at(2) == 'F' &&
           header.at(3) == 'F' && header.at(8) == 'W' && header.at(9) == 'E' &&
           header.at(10) == 'B' && header.at(11) == 'P';
}
} // namespace

bool prepare_image(std::string_view source_path,
                   const std::string &output_path) {
    const std::string source{source_path};

    const std::optional<std::size_t> source_size =
        engine::platform::file::file_io::size(source);

    if (source_size.has_value() && *source_size > 0U &&
        *source_size <= item_image_limit && is_webp_file(source)) {
        if (source == output_path) {
            return true;
        }

        return engine::platform::file::file_io::copy_stream(
            {.source = source, .destination = output_path});
    }

    const std::optional<engine::media::image> image =
        engine::media::image::load(source);

    if (!image.has_value()) {
        return false;
    }

    int edge = std::min(max_webp_edge, std::max(image->width, image->height));

    if (edge <= 0) {
        return false;
    }

    while (true) {
        engine::media::image scaled = *image;

        if (!scaled.scale_to_fit(edge)) {
            return false;
        }

        if (!scaled.save_webp(output_path, output_quality)) {
            return false;
        }

        const std::optional<std::size_t> size =
            engine::platform::file::file_io::size(output_path);

        if (!size.has_value()) {
            return false;
        }

        if (*size > 0U && *size <= item_image_limit) {
            return true;
        }

        if (edge <= 1) {
            engine::platform::file::file_io::remove(output_path);
            return false;
        }

        edge = std::max(1, edge * 3 / 4);
    }
}
} // namespace manotete::game::item
