#include "manotete/engine/core/digest_memo.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::core {
namespace {
/// The marker that opens every memo file. A view because the bytes are only
/// ever compared and copied, never owned.
constexpr std::string_view memo_magic = "MANOTETEDMEM";

constexpr std::uint32_t memo_revision = 1;

/// The suffix of a memo file, derived from its digest. A view because it is
/// only ever appended to the digest's hex form.
constexpr std::string_view memo_extension = ".bin";

constexpr std::size_t magic_size = memo_magic.size();
constexpr std::size_t revision_size = sizeof(std::uint32_t);
constexpr std::size_t width_size = sizeof(std::uint64_t);
constexpr std::size_t digest_size = sizeof(sha256_digest);

constexpr std::size_t record_size =
    magic_size + revision_size + (width_size * 2) + digest_size;

std::optional<digest_memo_entry> stamp_of(const std::string &path) {
    const std::optional<std::size_t> size = platform::file::file_io::size(path);

    const std::optional<std::int64_t> modified =
        platform::file::file_io::modified(path);

    if (!size.has_value() || !modified.has_value()) {
        return std::nullopt;
    }

    digest_memo_entry stamp;
    stamp.size = static_cast<std::uint64_t>(*size);
    stamp.modified = *modified;

    return stamp;
}

std::optional<digest_memo_entry> read_memo(const std::string &path) {
    try {
        const std::vector<std::uint8_t> bytes =
            platform::file::file_io::read(path);

        return digest_memo_decode(bytes.data(), bytes.size());
    } catch (const std::exception &) {
        return std::nullopt;
    }
}
} // namespace

std::string digest_memo_file_name(const std::string &path) {
    return sha256_hex(sha256(path.data(), path.size())) + memo_extension.data();
}

std::vector<std::uint8_t> digest_memo_encode(const digest_memo_entry &entry) {
    std::vector<std::uint8_t> bytes(record_size, 0);

    std::ranges::copy(std::span{memo_magic}.first(magic_size),
                      std::span{bytes}.first(magic_size).begin());

    std::span<std::uint8_t> cursor{std::span{bytes}.subspan(magic_size)};

    bytes::put_u32_le(cursor.data(), memo_revision);
    cursor = cursor.subspan(revision_size);

    bytes::put_u64_le(cursor.data(), entry.size);
    cursor = cursor.subspan(width_size);

    bytes::put_u64_le(cursor.data(),
                      static_cast<std::uint64_t>(entry.modified));

    cursor = cursor.subspan(width_size);

    std::ranges::copy(entry.digest, cursor.first(digest_size).begin());

    return bytes;
}

std::optional<digest_memo_entry> digest_memo_decode(const std::uint8_t *data,
                                                    std::size_t size) {
    if (data == nullptr || size != record_size) {
        return std::nullopt;
    }

    std::span<const std::uint8_t> cursor{data, size};

    if (std::memcmp(cursor.data(), memo_magic.data(), magic_size) != 0) {
        return std::nullopt;
    }

    cursor = cursor.subspan(magic_size);

    if (get_u32_le(cursor.data()) != memo_revision) {
        return std::nullopt;
    }

    cursor = cursor.subspan(revision_size);

    digest_memo_entry entry;
    entry.size = get_u64_le(cursor.data());
    cursor = cursor.subspan(width_size);

    entry.modified = std::bit_cast<std::int64_t>(get_u64_le(cursor.data()));
    cursor = cursor.subspan(width_size);

    std::ranges::copy(cursor.first(digest_size), entry.digest.begin());

    return entry;
}

struct digest_memo::impl {
    std::string directory;
    std::unordered_map<std::string, sha256_digest> session;

    [[nodiscard]] std::string path_of(const std::string &path) const;
};

std::string digest_memo::impl::path_of(const std::string &path) const {
    return platform::file::join(
        {.directory = directory, .name = digest_memo_file_name(path)});
}

digest_memo::digest_memo(const std::string &directory)
    : impl_(std::make_unique<impl>()) {
    impl_->directory = directory;
    platform::file::file_io::make_dir(directory);
}

digest_memo::~digest_memo() = default;

sha256_digest digest_memo::digest(const std::string &path) {
    impl &api = *impl_;

    const auto found = api.session.find(path);

    if (found != api.session.end()) {
        return found->second;
    }

    const std::string memo_path = api.path_of(path);

    std::optional<digest_memo_entry> stamp = stamp_of(path);

    if (stamp.has_value()) {
        const std::optional<digest_memo_entry> memo = read_memo(memo_path);

        if (memo && memo->size == stamp->size &&
            memo->modified == stamp->modified) {
            api.session.emplace(path, memo->digest);
            return memo->digest;
        }
    }

    const sha256_digest result = sha256::sha256_file(path);

    if (stamp.has_value()) {
        stamp->digest = result;
        const std::vector<std::uint8_t> bytes = digest_memo_encode(*stamp);
        platform::file::file_io::write(memo_path, bytes.data(), bytes.size());
    }

    api.session.emplace(path, result);
    return result;
}
} // namespace manotete::engine::core
