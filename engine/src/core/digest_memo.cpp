#include "mano/engine/core/digest_memo.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "mano/engine/platform/file.h"

namespace mano::engine::core {
namespace {

constexpr const char memo_magic[] = "MANODMEM";
constexpr std::uint32_t memo_revision = 1;
constexpr const char memo_extension[] = ".bin";

constexpr std::size_t magic_size = sizeof(memo_magic) - 1;
constexpr std::size_t revision_size = sizeof(std::uint32_t);
constexpr std::size_t width_size = sizeof(std::uint64_t);
constexpr std::size_t digest_size = sizeof(sha256_digest);

constexpr std::size_t record_size =
    magic_size + revision_size + width_size * 2 + digest_size;

void put_u32(std::uint8_t *cursor, std::uint32_t value) {
    for (std::size_t index = 0; index < revision_size; ++index) {
        cursor[index] = static_cast<std::uint8_t>(value >> (index * 8));
    }
}

void put_u64(std::uint8_t *cursor, std::uint64_t value) {
    for (std::size_t index = 0; index < width_size; ++index) {
        cursor[index] = static_cast<std::uint8_t>(value >> (index * 8));
    }
}

std::uint32_t get_u32(const std::uint8_t *cursor) {
    std::uint32_t value = 0;

    for (std::size_t index = 0; index < revision_size; ++index) {
        value |= static_cast<std::uint32_t>(cursor[index]) << (index * 8);
    }

    return value;
}

std::uint64_t get_u64(const std::uint8_t *cursor) {
    std::uint64_t value = 0;

    for (std::size_t index = 0; index < width_size; ++index) {
        value |= static_cast<std::uint64_t>(cursor[index]) << (index * 8);
    }

    return value;
}

std::optional<digest_memo_entry> stamp_of(const std::string &path) {
    const std::optional<std::size_t> size = platform::file::size(path);
    const std::optional<std::int64_t> modified = platform::file::modified(path);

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
        const std::vector<std::uint8_t> bytes = platform::file::read(path);

        return digest_memo_decode(bytes.data(), bytes.size());
    } catch (const std::exception &) {
        return std::nullopt;
    }
}

} // namespace

std::string digest_memo_file_name(const std::string &path) {
    return sha256_hex(sha256(path.data(), path.size())) + memo_extension;
}

std::vector<std::uint8_t> digest_memo_encode(const digest_memo_entry &entry) {
    std::vector<std::uint8_t> bytes(record_size, 0);
    std::uint8_t *cursor = bytes.data();

    std::memcpy(cursor, memo_magic, magic_size);
    cursor += magic_size;

    put_u32(cursor, memo_revision);
    cursor += revision_size;

    put_u64(cursor, entry.size);
    cursor += width_size;

    put_u64(cursor, static_cast<std::uint64_t>(entry.modified));
    cursor += width_size;

    std::memcpy(cursor, entry.digest.data(), digest_size);

    return bytes;
}

std::optional<digest_memo_entry> digest_memo_decode(const std::uint8_t *data,
                                                    std::size_t size) {
    if (data == nullptr || size != record_size) {
        return std::nullopt;
    }

    if (std::memcmp(data, memo_magic, magic_size) != 0) {
        return std::nullopt;
    }

    const std::uint8_t *cursor = data + magic_size;

    if (get_u32(cursor) != memo_revision) {
        return std::nullopt;
    }

    cursor += revision_size;

    digest_memo_entry entry;
    entry.size = get_u64(cursor);
    cursor += width_size;

    entry.modified = std::bit_cast<std::int64_t>(get_u64(cursor));
    cursor += width_size;

    std::memcpy(entry.digest.data(), cursor, digest_size);

    return entry;
}

struct digest_memo::impl {
    std::string directory;
    std::unordered_map<std::string, sha256_digest> session;

    std::string path_of(const std::string &path) const;
};

std::string digest_memo::impl::path_of(const std::string &path) const {
    return platform::file::join(directory, digest_memo_file_name(path));
}

digest_memo::digest_memo(const std::string &directory)
    : impl_(std::make_unique<impl>()) {
    impl_->directory = directory;
    platform::file::make_dir(directory);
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

    const sha256_digest result = sha256_file(path);

    if (stamp.has_value()) {
        stamp->digest = result;

        const std::vector<std::uint8_t> bytes = digest_memo_encode(*stamp);

        platform::file::write(memo_path, bytes.data(), bytes.size());
    }

    api.session.emplace(path, result);
    return result;
}

} // namespace mano::engine::core
