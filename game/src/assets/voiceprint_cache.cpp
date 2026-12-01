#include "mano/game/assets/voiceprint_cache.h"

#include <algorithm>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

namespace mano::game::assets {
namespace {

constexpr const char *voiceprint_subdirectory = "voiceprints";
constexpr const char voiceprint_extension[] = ".bin";
constexpr const char voiceprint_magic[] = "MANOVPRN";

constexpr std::size_t magic_size = sizeof(voiceprint_magic) - 1;
constexpr std::size_t revision_size = sizeof(std::uint32_t);
constexpr std::size_t digest_size = sizeof(engine::core::sha256_digest);
constexpr std::size_t count_size = sizeof(std::uint32_t);
constexpr std::size_t float_size = sizeof(float);

constexpr std::size_t record_size =
    magic_size + revision_size + digest_size * 2 + count_size;

constexpr std::size_t max_embedding_floats = 1u << 16;

constexpr std::size_t voiceprint_size(std::size_t floats) {
    return record_size + floats * float_size;
}

void put_u32(std::uint8_t *cursor, std::uint32_t value) {
    cursor[0] = static_cast<std::uint8_t>(value & 0xFFU);
    cursor[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
    cursor[2] = static_cast<std::uint8_t>((value >> 16) & 0xFFU);
    cursor[3] = static_cast<std::uint8_t>((value >> 24) & 0xFFU);
}

std::uint32_t get_u32(const std::uint8_t *cursor) {
    return static_cast<std::uint32_t>(cursor[0]) |
           (static_cast<std::uint32_t>(cursor[1]) << 8) |
           (static_cast<std::uint32_t>(cursor[2]) << 16) |
           (static_cast<std::uint32_t>(cursor[3]) << 24);
}

std::size_t extension_length() { return sizeof(voiceprint_extension) - 1; }

std::string stem_of(const std::string &name) {
    if (name.size() <= extension_length()) {
        return {};
    }

    const std::size_t cut = name.size() - extension_length();

    if (name.compare(cut, std::string::npos, voiceprint_extension) != 0) {
        return {};
    }

    return name.substr(0, cut);
}

} // namespace

std::string voiceprint_file_name(const engine::core::sha256_digest &sample) {
    return engine::core::sha256_hex(sample) + voiceprint_extension;
}

std::vector<std::uint8_t> voiceprint_encode(const voiceprint_entry &entry) {
    std::vector<std::uint8_t> bytes(voiceprint_size(entry.embedding.size()), 0);
    std::uint8_t *cursor = bytes.data();

    std::memcpy(cursor, voiceprint_magic, magic_size);
    cursor += magic_size;

    put_u32(cursor, entry.revision);
    cursor += revision_size;

    std::memcpy(cursor, entry.sample.data(), digest_size);
    cursor += digest_size;

    std::memcpy(cursor, entry.model.data(), digest_size);
    cursor += digest_size;

    put_u32(cursor, static_cast<std::uint32_t>(entry.embedding.size()));
    cursor += count_size;

    if (!entry.embedding.empty()) {
        std::memcpy(cursor, entry.embedding.data(),
                    entry.embedding.size() * float_size);
    }

    return bytes;
}

std::optional<voiceprint_entry> voiceprint_decode(const std::uint8_t *data,
                                                  std::size_t size) {
    if (data == nullptr || size < record_size) {
        return std::nullopt;
    }

    if (std::memcmp(data, voiceprint_magic, magic_size) != 0) {
        return std::nullopt;
    }

    const std::uint8_t *cursor = data + magic_size;

    voiceprint_entry entry;
    entry.revision = get_u32(cursor);
    cursor += revision_size;

    std::memcpy(entry.sample.data(), cursor, digest_size);
    cursor += digest_size;

    std::memcpy(entry.model.data(), cursor, digest_size);
    cursor += digest_size;

    const std::uint32_t floats = get_u32(cursor);
    cursor += count_size;

    if (floats == 0 || floats > max_embedding_floats ||
        size != voiceprint_size(floats)) {
        return std::nullopt;
    }

    entry.embedding.resize(floats);
    std::memcpy(entry.embedding.data(), cursor, floats * float_size);

    return entry;
}

std::vector<std::string> voiceprint_prune(voiceprint_index &index,
                                          const std::string &key,
                                          std::size_t capacity) {
    if (!key.empty()) {
        index.keys.erase(std::remove(index.keys.begin(), index.keys.end(), key),
                         index.keys.end());

        index.keys.push_back(key);
    }

    if (index.keys.size() <= capacity) {
        return {};
    }

    const auto overflow =
        static_cast<std::ptrdiff_t>(index.keys.size() - capacity);

    const std::vector<std::string> dropped(index.keys.begin(),
                                           index.keys.begin() + overflow);

    index.keys.erase(index.keys.begin(), index.keys.begin() + overflow);
    return dropped;
}

struct voiceprint_cache::impl {
    std::string directory;
    voiceprint_index index;
    bool indexed = false;
    bool warned = false;

    std::string path_of(const std::string &key) const;
    void build_index();
    void warn();
    void use(const std::string &key);
};

std::string voiceprint_cache::impl::path_of(const std::string &key) const {
    return engine::platform::file::join(directory, key + voiceprint_extension);
}

void voiceprint_cache::impl::build_index() {
    indexed = true;
    index.keys.clear();

    int count = 0;
    char **found = SDL_GlobDirectory(directory.c_str(), "*.bin", 0, &count);

    if (found == nullptr) {
        return;
    }

    std::vector<std::pair<std::int64_t, std::string>> entries;

    for (int position = 0; position < count; ++position) {
        if (found[position] == nullptr) {
            continue;
        }

        const std::string key = stem_of(found[position]);

        if (key.empty()) {
            continue;
        }

        const std::optional<std::int64_t> modified =
            engine::platform::file::modified(path_of(key));

        entries.emplace_back(modified.value_or(0), key);
    }

    SDL_free(found);

    std::sort(entries.begin(), entries.end());

    for (const std::pair<std::int64_t, std::string> &entry : entries) {
        index.keys.push_back(entry.second);
    }
}

void voiceprint_cache::impl::warn() {
    if (warned) {
        return;
    }

    warned = true;
    engine::core::log_warning(engine::i18n::key::logVoiceprintCacheFailed);
}

void voiceprint_cache::impl::use(const std::string &key) {
    for (const std::string &dropped :
         voiceprint_prune(index, key, voiceprint_capacity)) {
        engine::platform::file::remove(path_of(dropped));
    }
}

voiceprint_cache::voiceprint_cache(const std::string &user_dir)
    : impl_(std::make_unique<impl>()) {
    impl_->directory =
        engine::platform::file::join(user_dir, voiceprint_subdirectory);

    if (!engine::platform::file::exists(impl_->directory)) {
        engine::platform::file::make_dir(impl_->directory);
    }
}

voiceprint_cache::~voiceprint_cache() = default;

bool voiceprint_cache::load(const engine::core::sha256_digest &sample,
                            const engine::core::sha256_digest &model,
                            std::vector<float> &out) {
    if (!impl_->indexed) {
        impl_->build_index();
    }

    const std::string key = engine::core::sha256_hex(sample);

    if (std::find(impl_->index.keys.begin(), impl_->index.keys.end(), key) ==
        impl_->index.keys.end()) {
        return false;
    }

    std::vector<std::uint8_t> bytes;

    try {
        bytes = engine::platform::file::read(impl_->path_of(key));
    } catch (const std::exception &) {
        impl_->warn();
        return false;
    }

    const std::optional<voiceprint_entry> entry =
        voiceprint_decode(bytes.data(), bytes.size());

    if (!entry || entry->revision != voiceprint_revision ||
        entry->sample != sample || entry->model != model) {
        engine::platform::file::remove(impl_->path_of(key));

        impl_->index.keys.erase(std::remove(impl_->index.keys.begin(),
                                            impl_->index.keys.end(), key),
                                impl_->index.keys.end());

        impl_->warn();
        return false;
    }

    impl_->use(key);
    out = std::move(entry->embedding);
    return true;
}

void voiceprint_cache::store(const engine::core::sha256_digest &sample,
                             const engine::core::sha256_digest &model,
                             const std::vector<float> &embedding) {
    if (!impl_->indexed) {
        impl_->build_index();
    }

    if (embedding.empty()) {
        return;
    }

    voiceprint_entry entry;
    entry.revision = voiceprint_revision;
    entry.sample = sample;
    entry.model = model;
    entry.embedding = embedding;

    const std::vector<std::uint8_t> bytes = voiceprint_encode(entry);
    const std::string key = engine::core::sha256_hex(sample);
    const std::string destination = impl_->path_of(key);
    const std::string temporary = destination + ".writing";

    const bool written =
        engine::platform::file::write(temporary, bytes.data(), bytes.size());

    engine::platform::file::remove(destination);

    if (!written || !engine::platform::file::rename(temporary, destination)) {
        engine::platform::file::remove(temporary);
        impl_->warn();
        return;
    }

    impl_->use(key);
}

const std::string &voiceprint_cache::directory() const {
    return impl_->directory;
}

} // namespace mano::game::assets
