#include "manotete/game/about/document_format.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>

#include "manotete/engine/core/utf8.h"

namespace manotete::game::about {
struct document_format::impl {
    struct glyph_fold {
        char32_t from;
        std::string_view to;
    };

    static constexpr std::array glyph_folds = std::to_array<glyph_fold>({
        {.from = U'\u00A0', .to = " "},   {.from = U'\u00A7', .to = "Sec. "},
        {.from = U'\u00A9', .to = "(c)"}, {.from = U'\u00AB', .to = "\""},
        {.from = U'\u00AE', .to = "(r)"}, {.from = U'\u00B0', .to = "deg"},
        {.from = U'\u00B7', .to = "*"},   {.from = U'\u00BB', .to = "\""},
        {.from = U'\u00D7', .to = "x"},   {.from = U'\u2002', .to = " "},
        {.from = U'\u2003', .to = " "},   {.from = U'\u2007', .to = " "},
        {.from = U'\u2008', .to = " "},   {.from = U'\u2009', .to = " "},
        {.from = U'\u200A', .to = " "},   {.from = U'\u200B', .to = ""},
        {.from = U'\u200C', .to = ""},    {.from = U'\u200D', .to = ""},
        {.from = U'\u2010', .to = "-"},   {.from = U'\u2011', .to = "-"},
        {.from = U'\u2012', .to = "-"},   {.from = U'\u2013', .to = "-"},
        {.from = U'\u2014', .to = " - "}, {.from = U'\u2015', .to = "-"},
        {.from = U'\u2018', .to = "'"},   {.from = U'\u2019', .to = "'"},
        {.from = U'\u201A', .to = ","},   {.from = U'\u201B', .to = "'"},
        {.from = U'\u201C', .to = "\""},  {.from = U'\u201D', .to = "\""},
        {.from = U'\u201E', .to = "\""},  {.from = U'\u2026', .to = "..."},
        {.from = U'\u202F', .to = " "},   {.from = U'\u205F', .to = " "},
        {.from = U'\u2060', .to = ""},    {.from = U'\u2122', .to = "(tm)"},
        {.from = U'\u2212', .to = "-"},   {.from = U'\uFEFF', .to = ""},
    });

    static void append_folded(std::string &out, std::string_view text) {
        std::size_t offset = 0;

        while (offset < text.size()) {
            const engine::core::utf8_codepoint decoded =
                engine::core::utf8_decode(text, offset);

            if (decoded.code < 0x80U) {
                out.push_back(static_cast<char>(decoded.code));
            } else {
                // The ranges algorithm returns a class iterator here, so the
                // qualified-auto suggestion does not compile.
                // NOLINTNEXTLINE(readability-qualified-auto)
                const auto found = std::ranges::lower_bound(
                    glyph_folds, decoded.code, {}, &glyph_fold::from);

                if (found != std::ranges::end(glyph_folds) &&
                    found->from == decoded.code) {
                    out.append(found->to);
                }
            }

            offset += decoded.length;
        }
    }

    static bool is_separator_line(std::string_view line) {
        if (line.size() < 3) {
            return false;
        }

        const char glyph = line.front();

        const bool prose = (glyph >= 'A' && glyph <= 'Z') ||
                           (glyph >= 'a' && glyph <= 'z') ||
                           (glyph >= '0' && glyph <= '9') || glyph == ' ';

        if (prose) {
            return false;
        }

        return std::ranges::all_of(
            line, [glyph](char character) { return character == glyph; });
    }

    static void trim_line(std::string_view &line) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' ||
                                 line.back() == '\t')) {
            line.remove_suffix(1);
        }

        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
            line.remove_prefix(1);
        }
    }

    static void append_markup_folded(std::string &out, std::string_view line) {
        std::size_t index = 0;

        while (index < line.size()) {
            const char character = line.at(index);

            if (character == '`') {
                ++index;
                continue;
            }

            if (character == '*' && index + 1 < line.size() &&
                line.at(index + 1) == '*') {
                index += 2;
                continue;
            }

            if (character == '[') {
                const std::size_t close = line.find(']', index + 1);

                if (close != std::string_view::npos &&
                    close + 1 < line.size() && line.at(close + 1) == '(') {
                    const std::size_t end = line.find(')', close + 2);

                    if (end != std::string_view::npos) {
                        append_markup_folded(
                            out, line.substr(index + 1, close - index - 1));

                        const std::string_view target =
                            line.substr(close + 2, end - close - 2);

                        if (target.starts_with("http://") ||
                            target.starts_with("https://")) {
                            out.append(" (");
                            out.append(target);
                            out.push_back(')');
                        }

                        index = end + 1;
                        continue;
                    }
                }
            }

            out.push_back(character);
            ++index;
        }
    }

    struct paragraph_stream {
        std::string *out = nullptr;
        std::string paragraph;
        bool started = false;

        void emit(std::string_view block) {
            if (block.empty()) {
                return;
            }

            if (started) {
                out->append("\n\n");
            }

            out->append(block);
            started = true;
        }

        void flush() {
            emit(paragraph);
            paragraph.clear();
        }

        void add_plain(std::string_view line) {
            if (!paragraph.empty()) {
                paragraph.push_back(' ');
            }

            paragraph.append(line);
        }

        void add_markup(std::string_view line) {
            if (!paragraph.empty()) {
                paragraph.push_back(' ');
            }

            append_markup_folded(paragraph, line);
        }
    };

    static void append_reflowed(std::string &out, std::string_view text) {
        paragraph_stream stream{.out = &out, .paragraph = {}, .started = false};

        std::size_t offset = 0;

        while (offset < text.size()) {
            const std::size_t break_at = text.find('\n', offset);

            const std::size_t line_end =
                break_at == std::string_view::npos ? text.size() : break_at;

            std::string_view line = text.substr(offset, line_end - offset);

            trim_line(line);

            if (line.empty() || is_separator_line(line)) {
                stream.flush();

                if (!line.empty()) {
                    stream.emit(line);
                }
            } else {
                stream.add_plain(line);
            }

            if (break_at == std::string_view::npos) {
                break;
            }

            offset = break_at + 1;
        }

        stream.flush();
    }

    static bool is_bullet_line(std::string_view line) {
        return line.size() >= 2 &&
               (line.front() == '-' || line.front() == '*' ||
                line.front() == '+') &&
               line.at(1) == ' ';
    }

    static void fold_markdown_line(paragraph_stream &stream,
                                   std::string_view line) {
        if (line.empty()) {
            stream.flush();
            return;
        }

        if (line.front() == '#') {
            stream.flush();

            std::size_t hashes = 0;

            while (hashes < line.size() && line.at(hashes) == '#') {
                ++hashes;
            }

            line.remove_prefix(hashes);

            if (!line.empty() && line.front() == ' ') {
                line.remove_prefix(1);
            }

            std::string heading;
            append_markup_folded(heading, line);
            stream.emit(heading);
            return;
        }

        if (is_bullet_line(line)) {
            stream.flush();
            stream.paragraph.assign("- ");
            append_markup_folded(stream.paragraph, line.substr(2));
            return;
        }

        if (line.front() == '>') {
            line.remove_prefix(1);

            if (!line.empty() && line.front() == ' ') {
                line.remove_prefix(1);
            }
        }

        stream.add_markup(line);
    }

    static void append_markdown_folded(std::string &out,
                                       std::string_view text) {
        paragraph_stream stream{.out = &out, .paragraph = {}, .started = false};

        std::size_t offset = 0;

        while (offset < text.size()) {
            const std::size_t break_at = text.find('\n', offset);

            const std::size_t line_end =
                break_at == std::string_view::npos ? text.size() : break_at;

            std::string_view line = text.substr(offset, line_end - offset);

            trim_line(line);
            fold_markdown_line(stream, line);

            if (break_at == std::string_view::npos) {
                break;
            }

            offset = break_at + 1;
        }

        stream.flush();
    }
};

std::string document_format::format_license(std::string_view text) {
    std::string folded;
    folded.reserve(text.size());

    impl::append_folded(folded, text);

    std::string reflowed;
    reflowed.reserve(folded.size());

    impl::append_reflowed(reflowed, folded);

    return reflowed;
}

std::string document_format::format_markdown(std::string_view text) {
    std::string folded;
    folded.reserve(text.size());

    impl::append_folded(folded, text);

    std::string flattened;
    flattened.reserve(folded.size());

    impl::append_markdown_folded(flattened, folded);

    std::string reflowed;
    reflowed.reserve(flattened.size());

    impl::append_reflowed(reflowed, flattened);

    return reflowed;
}
} // namespace manotete::game::about
