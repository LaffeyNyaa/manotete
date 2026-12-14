#include "manotete/engine/ui/font.h"

#include <array>
#include <cstddef>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include "manotete/engine/platform/env.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::ui {
namespace {
/** The font files tried for the body text, best first. Views because a file
    name is only ever joined onto a directory. */
constexpr std::array<std::string_view, 11> body_files = {
    "msyh.ttc",
    "msyhbd.ttc",
    "simhei.ttf",
    "simsun.ttc",
    "Deng.ttf",
    "NotoSansCJK-Regular.ttc",
    "NotoSansSC-Regular.otf",
    "wqy-microhei.ttc",
    "wqy-zenhei.ttc",
    "DroidSansFallbackFull.ttf",
    "DroidSansFallback.ttf",
};

/** The font files tried for the title text, best first. Views because a file
    name is only ever joined onto a directory. */
constexpr std::array<std::string_view, 11> title_files = {
    "msyhbd.ttc",
    "simhei.ttf",
    "msyh.ttc",
    "Deng.ttf",
    "simsun.ttc",
    "NotoSansCJK-Bold.ttc",
    "NotoSansCJK-Regular.ttc",
    "wqy-microhei.ttc",
    "wqy-zenhei.ttc",
    "DroidSansFallbackFull.ttf",
    "DroidSansFallback.ttf",
};

const char *font_directory(std::size_t index,
                           [[maybe_unused]] std::string &scratch) {
#ifdef __ANDROID__
    /** The system font folders, searched in order. Views because a folder name
        is only ever read by the enumeration. */
    static constexpr std::string_view directories[] = {
        "/system/fonts",
        "/product/fonts",
        "/vendor/fonts",
    };

    return index < std::size(directories) ? directories[index].data() : nullptr;
#else
#ifdef _WIN32
    if (index != 0) {
        return nullptr;
    }

    const std::optional<std::string> windows_dir = platform::read_env("WINDIR");

    if (windows_dir.has_value() && !windows_dir->empty()) {
        scratch = *windows_dir + "/Fonts";
    } else {
        scratch = "C:/Windows/Fonts";
    }

    return scratch.c_str();
#else
    if (index == 0) {
        return "/usr/share/fonts";
    }

    if (index == 1) {
        return "/usr/local/share/fonts";
    }

    if (index == 2) {
        const std::optional<std::string> home = platform::read_env("HOME");

        if (!home.has_value() || home->empty()) {
            return nullptr;
        }

        scratch = *home + "/.local/share/fonts";
        return scratch.c_str();
    }

    return nullptr;
#endif
#endif
}

const char *pick_known_file(const std::span<const std::string_view> files,
                            std::string &out) {
    std::string scratch;

    for (std::size_t index = 0;; ++index) {
        const char *directory = font_directory(index, scratch);

        if (directory == nullptr) {
            return nullptr;
        }

        for (const std::string_view file : files) {
            const std::string candidate =
                std::string(directory) + "/" + std::string(file);

            if (platform::file::exists(candidate)) {
                out = candidate;
                return out.c_str();
            }
        }
    }
}

bool has_extension(const std::string &name) {
    if (name.size() < 4) {
        return false;
    }

    const std::string extension = name.substr(name.size() - 4);

    return SDL_strcasecmp(extension.c_str(), ".ttf") == 0 ||
           SDL_strcasecmp(extension.c_str(), ".ttc") == 0 ||
           SDL_strcasecmp(extension.c_str(), ".otf") == 0;
}

int face_score(FT_Face face) {
    int score = 0;

    if (FT_Get_Char_Index(face, 0x5C11) != 0) {
        score += 4;
    }

    if (FT_Get_Char_Index(face, 0x4E00) != 0) {
        score += 2;
    }

    if (FT_Get_Char_Index(face, 0x0041) != 0) {
        score += 1;
    }

    return score;
}

struct fallback_search {
    FT_Library library;
    std::string *out;
    int *best_score;
    int depth;
};

SDL_EnumerationResult visit_fallback(void *userdata, const char *directory,
                                     const char *name) {
    auto *search = static_cast<fallback_search *>(userdata);
    const std::string_view entry{name};

    if (!entry.empty() && entry.front() == '.') {
        return SDL_ENUM_CONTINUE;
    }

    const std::string candidate = std::string(directory) + "/" + name;

    SDL_PathInfo info;

    if (!SDL_GetPathInfo(candidate.c_str(), &info)) {
        return SDL_ENUM_CONTINUE;
    }

    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        if (search->depth < 8) {
            ++search->depth;
            SDL_EnumerateDirectory(candidate.c_str(), visit_fallback, search);
            --search->depth;
        }

        return *search->best_score >= 7 ? SDL_ENUM_SUCCESS : SDL_ENUM_CONTINUE;
    }

    if (info.type != SDL_PATHTYPE_FILE || !has_extension(candidate)) {
        return SDL_ENUM_CONTINUE;
    }

    FT_Face face = nullptr;

    if (FT_New_Face(search->library, candidate.c_str(), 0, &face) != 0) {
        return SDL_ENUM_CONTINUE;
    }

    const int score = face_score(face);
    FT_Done_Face(face);

    if (score > *search->best_score) {
        *search->best_score = score;
        *search->out = candidate;
    }

    return *search->best_score >= 7 ? SDL_ENUM_SUCCESS : SDL_ENUM_CONTINUE;
}

bool find_fallback(FT_Library library, std::string &out) {
    std::string scratch;
    int score = 0;

    for (std::size_t index = 0;; ++index) {
        const char *directory = font_directory(index, scratch);

        if (directory == nullptr) {
            break;
        }

        fallback_search search{
            .library = library,
            .out = &out,
            .best_score = &score,
            .depth = 0,
        };

        SDL_EnumerateDirectory(directory, visit_fallback, &search);

        if (score >= 7) {
            break;
        }
    }

    return score > 0;
}
} // namespace

std::string find_body_path() {
    std::string path;

    if (pick_known_file(body_files, path) != nullptr) {
        return path;
    }

    FT_Library library = nullptr;

    if (FT_Init_FreeType(&library) != 0) {
        return {};
    }

    std::string result;

    if (find_fallback(library, result)) {
        result.swap(path);
    }

    FT_Done_FreeType(library);
    return path;
}

std::string find_title_path() {
    std::string path;

    if (pick_known_file(title_files, path) != nullptr) {
        return path;
    }

    return find_body_path();
}

std::string find_fallback_path() {
    FT_Library library = nullptr;

    if (FT_Init_FreeType(&library) != 0) {
        return {};
    }

    std::string path;

    if (!find_fallback(library, path)) {
        path.clear();
    }

    FT_Done_FreeType(library);
    return path;
}
} // namespace manotete::engine::ui
