#include "manotete/engine/ui/font.h"

#include <array>
#include <cstddef>
#include <exception>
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
/// The font folder to try at `index`; empty past the last one. The result may
/// name the caller's `scratch`, so it lives only until `scratch` next changes.
struct font_helpers {
    /// The font files tried for the body text, best first. Views because a file
    /// name is only ever joined onto a directory.
    static constexpr std::array<std::string_view, 11> body_files = {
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

    /// The font files tried for the title text, best first. Views because a
    /// file name is only ever joined onto a directory.
    static constexpr std::array<std::string_view, 11> title_files = {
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

    static std::string_view
    font_directory(std::size_t index, [[maybe_unused]] std::string &scratch) {
#ifdef __ANDROID__
        // The system font folders, searched in order. Views because a folder
        // name is only ever read by the enumeration.
        static constexpr std::array<std::string_view, 3> directories = {
            "/system/fonts",
            "/product/fonts",
            "/vendor/fonts",
        };

        return index < std::size(directories) ? directories.at(index)
                                              : std::string_view{};
#else
#ifdef _WIN32
        if (index != 0) {
            return {};
        }

        const std::optional<std::string> windows_dir =
            platform::env::read_env("WINDIR");

        if (windows_dir.has_value() && !windows_dir->empty()) {
            scratch = *windows_dir + "/Fonts";
        } else {
            scratch = "C:/Windows/Fonts";
        }

        return scratch;
#else
        if (index == 0) {
            return "/usr/share/fonts";
        }

        if (index == 1) {
            return "/usr/local/share/fonts";
        }

        if (index == 2) {
            const std::optional<std::string> home =
                platform::env::read_env("HOME");

            if (!home.has_value() || home->empty()) {
                return {};
            }

            scratch = *home + "/.local/share/fonts";
            return scratch;
        }

        return {};
#endif
#endif
    }

    /// The first known font that exists under a searched folder.
    /// @throws std::bad_alloc when a container or string grows.
    static std::optional<std::string>
    pick_known_file(const std::span<const std::string_view> files) {
        std::string scratch;

        for (std::size_t index = 0;; ++index) {
            const std::string_view directory =
                font_helpers::font_directory(index, scratch);

            if (directory.empty()) {
                return std::nullopt;
            }

            for (const std::string_view file : files) {
                std::string candidate =
                    std::string(directory) + "/" + std::string(file);

                if (platform::file::file_io::exists(candidate)) {
                    return candidate;
                }
            }
        }
    }

    static bool has_extension(const std::string &name) {
        if (name.size() < 4) {
            return false;
        }

        const std::string extension = name.substr(name.size() - 4);

        return SDL_strcasecmp(extension.c_str(), ".ttf") == 0 ||
               SDL_strcasecmp(extension.c_str(), ".ttc") == 0 ||
               SDL_strcasecmp(extension.c_str(), ".otf") == 0;
    }

    static int face_score(FT_Face face) {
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

    static SDL_EnumerationResult
    visit_fallback(void *userdata, const char *directory, const char *name);

    static SDL_EnumerationResult visit_fallback_entry(fallback_search *search,
                                                      const char *directory,
                                                      const char *name) {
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

                SDL_EnumerateDirectory(candidate.c_str(), visit_fallback,
                                       search);

                --search->depth;
            }

            return *search->best_score >= 7 ? SDL_ENUM_SUCCESS
                                            : SDL_ENUM_CONTINUE;
        }

        if (info.type != SDL_PATHTYPE_FILE ||
            !font_helpers::has_extension(candidate)) {
            return SDL_ENUM_CONTINUE;
        }

        FT_Face face = nullptr;

        if (FT_New_Face(search->library, candidate.c_str(), 0, &face) != 0) {
            return SDL_ENUM_CONTINUE;
        }

        const int score = font_helpers::face_score(face);
        FT_Done_Face(face);

        if (score > *search->best_score) {
            *search->best_score = score;
            *search->out = candidate;
        }

        return *search->best_score >= 7 ? SDL_ENUM_SUCCESS : SDL_ENUM_CONTINUE;
    }

    static std::optional<std::string> find_fallback(FT_Library library) {
        std::string scratch;
        std::string best;
        int score = 0;

        for (std::size_t index = 0;; ++index) {
            const std::string_view directory =
                font_helpers::font_directory(index, scratch);

            if (directory.empty()) {
                break;
            }

            fallback_search search{
                .library = library,
                .out = &best,
                .best_score = &score,
                .depth = 0,
            };

            // Every folder view spans a whole literal or the current `scratch`,
            // so its data stays NUL-terminated for the enumerator.
            // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
            SDL_EnumerateDirectory(directory.data(), visit_fallback, &search);

            if (score >= 7) {
                break;
            }
        }

        if (score <= 0) {
            return std::nullopt;
        }

        return best;
    }
};

/// SDL enumerates through this C callback, so an exception must not unwind
/// through the library; a failed entry just lets the search continue.
SDL_EnumerationResult font_helpers::visit_fallback(void *userdata,
                                                   const char *directory,
                                                   const char *name) {
    auto *search = static_cast<font_helpers::fallback_search *>(userdata);

    try {
        return font_helpers::visit_fallback_entry(search, directory, name);
    } catch (const std::exception &) {
        return SDL_ENUM_CONTINUE;
    } catch (...) {
        return SDL_ENUM_CONTINUE;
    }
}
} // namespace

std::string find_body_path() {
    if (const std::optional<std::string> known =
            font_helpers::pick_known_file(font_helpers::body_files)) {
        return *known;
    }

    FT_Library library = nullptr;

    if (FT_Init_FreeType(&library) != 0) {
        return {};
    }

    std::string path =
        font_helpers::find_fallback(library).value_or(std::string());

    FT_Done_FreeType(library);
    return path;
}

std::string find_title_path() {
    if (const std::optional<std::string> known =
            font_helpers::pick_known_file(font_helpers::title_files)) {
        return *known;
    }

    return find_body_path();
}

std::string find_fallback_path() {
    FT_Library library = nullptr;

    if (FT_Init_FreeType(&library) != 0) {
        return {};
    }

    const std::string path =
        font_helpers::find_fallback(library).value_or(std::string());

    FT_Done_FreeType(library);
    return path;
}
} // namespace manotete::engine::ui
