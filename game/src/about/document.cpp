#include "manotete/game/about/document.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/game/about/licenses_embedded.h"
#include "manotete/game/core/byte_cast.h"

namespace manotete::game::about {
struct document_io {
    /// Printed where the device font has no glyph for a typographic symbol: the
    /// rasterizer substitutes a question mark, so folding keeps legal prose
    /// about quotes, dashes and copyright signs readable without touching the
    /// files.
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

    /// A symbol with no entry falls out of the text instead of reaching the
    /// rasterizer: a dropped symbol always beats a page full of question marks.
    /// @param out Caller-owned result filled on success.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @throws std::bad_alloc when allocating state or buffers.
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

    /// A line of one repeated punctuation character is a divider the upstream
    /// used between license blocks; merged into the text around it, the run
    /// would turn into a stray line of dashes, so it keeps a paragraph of its
    /// own.
    /// @param line Borrowed UTF-8 line text; must outlive the call.
    /// @return True when is separator line holds; false otherwise.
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

    /// Drops the trailing carriage return and the surrounding blanks that every
    /// physical line carries before its content is classified.
    /// @param line Borrowed UTF-8 line text; must outlive the call.
    static void trim_line(std::string_view &line) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' ||
                                 line.back() == '\t')) {
            line.remove_suffix(1);
        }

        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
            line.remove_prefix(1);
        }
    }

    /// Folds one Markdown line to the plain prose the pane shows: code spans
    /// and emphasis lose their markers, and a link keeps its text plus the
    /// address when it points at the web rather than into the repository.
    /// @param out Caller-owned result filled on success.
    /// @param line Borrowed UTF-8 line text; must outlive the call.
    /// @throws std::bad_alloc when allocating state or buffers.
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

    /// Accumulates hard-wrapped lines into one paragraph and separates emitted
    /// blocks with a blank line, the shape both reflows write.
    struct paragraph_stream {
        std::string *out = nullptr;
        std::string paragraph;
        bool started = false;

        void emit(std::string_view block);
        void flush();
        void add_plain(std::string_view line);
        void add_markup(std::string_view line);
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

    /// A bullet marker is one punctuation glyph followed by a space.
    /// @param line Borrowed UTF-8 line text; must outlive the call.
    /// @return True when is bullet line holds; false otherwise.
    static bool is_bullet_line(std::string_view line) {
        return line.size() >= 2 &&
               (line.front() == '-' || line.front() == '*' ||
                line.front() == '+') &&
               line.at(1) == ' ';
    }

    /// Routes one trimmed Markdown line: a blank line and a heading close the
    /// open paragraph, a bullet starts a fresh one, and a quote merges into the
    /// paragraph like plain prose.
    /// @param stream Mutable paragraph stream accumulating the folded text.
    /// @param line Borrowed UTF-8 line text; must outlive the call.
    /// @throws std::bad_alloc when allocating state or buffers.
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

    /// Turns the Markdown structure into the pane's paragraph stream: a heading
    /// is a block of its own, a bullet keeps one line, and a quote merges into
    /// its paragraph, so the written offer reads like the license pages beside
    /// it.
    /// @param out Caller-owned result filled on success.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @throws std::exception when a called operation fails or allocates.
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

    /// The About documents arrive as one raw DEFLATE arena so the binary
    /// carries their compressed bytes; the arena inflates on the first text
    /// request, which is exactly when the pane first builds a document, and
    /// then lives for the process because the pane may re-show any row at any
    /// time.
    struct embedded_documents {
        [[nodiscard]] static bool contains(std::string_view file) {
            return find(file).has_value();
        }

        std::string_view text(std::string_view file) {
            const auto entry = find(file);

            if (!entry.has_value()) {
                return {};
            }

            if (!ensure_loaded()) {
                return {};
            }

            const std::size_t end = entry->offset + entry->raw_size;

            if (end > arena.size()) {
                return {};
            }

            const std::span<const std::uint8_t> slice =
                std::span<const std::uint8_t>{arena}.subspan(entry->offset,
                                                             entry->raw_size);

            return std::string_view{
                core::as_chars(slice.data()),
                slice.size(),
            };
        }

        struct document_ref {
            std::size_t offset = 0;
            std::size_t raw_size = 0;
        };

        static std::optional<document_ref> find(std::string_view file) {
            const std::span table{
                static_cast<const embedded_license *>(embedded_licenses),
                embedded_license_count,
            };

            const auto found =
                std::ranges::find_if(table, [file](const auto &entry) {
                    return entry.file == file;
                });

            if (found == table.end()) {
                return {};
            }

            return document_ref{
                .offset = found->offset,
                .raw_size = found->raw_size,
            };
        }

        bool ensure_loaded() {
            if (failed) {
                return false;
            }

            if (!arena.empty()) {
                return true;
            }

            const engine::core::const_byte_span blob{
                std::as_bytes(
                    std::span{static_cast<const unsigned char *>(licenses_blob),
                              licenses_blob_size}),
            };

            failed = !engine::platform::archive::archive_io::raw_inflate(
                blob, licenses_raw_size, arena);

            if (failed) {
                arena.clear();
            }

            return !failed;
        }

        std::vector<std::uint8_t> arena;
        bool failed = false;
    };

    static embedded_documents &documents() {
        static embedded_documents instance;
        return instance;
    }
};

void document_io::paragraph_stream::emit(std::string_view block) {
    if (block.empty()) {
        return;
    }

    if (started) {
        out->append("\n\n");
    }

    out->append(block);
    started = true;
}

void document_io::paragraph_stream::flush() {
    emit(paragraph);
    paragraph.clear();
}

void document_io::paragraph_stream::add_plain(std::string_view line) {
    if (!paragraph.empty()) {
        paragraph.push_back(' ');
    }

    paragraph.append(line);
}

void document_io::paragraph_stream::add_markup(std::string_view line) {
    if (!paragraph.empty()) {
        paragraph.push_back(' ');
    }

    append_markup_folded(paragraph, line);
}

/// License files wrap at the upstream's own column, which would leave ragged
/// short lines and split words across the pane; a blank line starts a
/// paragraph, the hard wraps inside one are rejoined, and the pane then wraps
/// the whole paragraph to its own width.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.

std::string format_license(std::string_view text) {
    std::string folded;
    folded.reserve(text.size());

    document_io::append_folded(folded, text);

    std::string reflowed;
    reflowed.reserve(folded.size());

    document_io::append_reflowed(reflowed, folded);

    return reflowed;
}

std::string format_markdown(std::string_view text) {
    std::string folded;
    folded.reserve(text.size());

    document_io::append_folded(folded, text);

    std::string flattened;
    flattened.reserve(folded.size());

    document_io::append_markdown_folded(flattened, folded);

    std::string reflowed;
    reflowed.reserve(flattened.size());

    document_io::append_reflowed(reflowed, flattened);

    return reflowed;
}

std::string_view embedded_license_text(std::string_view file) {
    return document_io::documents().text(file);
}

bool embedded_license_present(std::string_view file) {
    return document_io::embedded_documents::contains(file);
}
} // namespace manotete::game::about
