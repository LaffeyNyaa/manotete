#include "manotete/game/net/moderation.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/utf8.h"

namespace manotete::game::net {
namespace {
/// One folded code point and the index just past the bytes it was decoded from,
/// so a scan advances without holding a mutable index across calls.
struct folded_unit {
    std::uint32_t code = 0;
    std::size_t next = 0;
};

/// The prohibited and advertisement terms bucketed by their leading byte, so a
/// scan only compares the terms whose first character it actually contains.
struct word_buckets {
    std::array<std::vector<std::string_view>, 256> prohibited;
    std::array<std::vector<std::string_view>, 256> advertisement;
};

constexpr std::array<std::string_view, 125> prohibited_words = {
    "傻逼",    "傻屄",     "煞笔",     "煞筆",     "沙比",         "沙逼",
    "脑残",    "腦殘",     "智障",     "弱智",     "贱人",         "賤人",
    "婊子",    "妓女",     "母狗",     "骚货",     "騷貨",         "骚逼",
    "騷逼",    "骚b",      "贱货",     "賤貨",     "烂货",         "爛貨",
    "荡妇",    "蕩婦",     "畜生",     "杂种",     "雜種",         "狗杂种",
    "狗雜種",  "操你妈",   "操你媽",   "操你娘",   "草泥马",       "草泥馬",
    "干你娘",  "幹你娘",   "日你妈",   "日你媽",   "你妈死了",     "你媽死了",
    "死全家",  "去死吧",   "砍死你",   "杀了你",   "殺了你",       "弄死你",
    "强奸",    "強姦",     "轮奸",     "輪姦",     "性侵",         "嫖娼",
    "卖淫",    "賣淫",     "约炮",     "約炮",     "一夜情",       "裸聊",
    "裸照",    "全裸",     "露点",     "露點",     "做爱",         "做愛",
    "性交",    "口交",     "肛交",     "自慰",     "手淫",         "射精",
    "阴茎",    "陰莖",     "阴道",     "陰道",     "龟头",         "龜頭",
    "阴蒂",    "陰蒂",     "淫水",     "精液",     "卖片",         "賣片",
    "福利姬",  "援助交际", "援助交際", "开房",     "開房",         "包养",
    "包養",    "自杀",     "自殺",     "割腕",     "上吊",         "跳楼",
    "跳樓",    "fuck",     "fucking",  "fucker",   "motherfucker", "fuckyou",
    "fuckoff", "shit",     "shitty",   "bullshit", "bitch",        "bitching",
    "cunt",    "dick",     "cock",     "pussy",    "asshole",      "bastard",
    "slut",    "whore",    "nigger",   "nigga",    "faggot",       "retard",
    "rape",    "porn",     "nude",     "kys",      "killyourself",
};

constexpr std::array<std::string_view, 54> advertisement_words = {
    "加微信",   "加qq",     "加vx",     "加v信",    "微信号",   "微信號",
    "vx号",     "vx號",     "qq号",     "qq號",     "扫码",     "掃碼",
    "二维码",   "二維碼",   "群号",     "群號",     "代练",     "代練",
    "代充",     "外挂",     "外掛",     "私服",     "刷单",     "刷單",
    "返利",     "充值返利", "儲值返利", "博彩",     "赌球",     "賭球",
    "开户",     "開戶",     "办证",     "辦證",     "发票",     "發票",
    "贷款",     "貸款",     "免费领取", "免費領取", "点击链接", "點擊鏈接",
    "复制链接", "複製鏈接", "资源群",   "資源群",   "视频资源", "視頻資源",
    "色情网站", "色情網站", "成人网站", "成人網站", "onlyfans", "joinmydiscord",
};

constexpr std::array<std::string_view, 16> link_domains = {
    "com", "cn",  "net", "org", "io",   "me",   "cc",   "tv",
    "top", "xyz", "vip", "gg",  "link", "shop", "site", "app",
};

constexpr std::size_t moderation_scan_limit = 8192;

/// Decodes one code point at `index` and reports where the next begins, folding
/// an undecodable sequence to zero so the scan skips it.
/// @param text Text being scanned.
/// @param index Byte offset of the code point to decode.
/// @return The folded code point and the offset just past its bytes.
folded_unit decode_unit(std::string_view text, std::size_t index) {
    const engine::core::utf8_codepoint unit =
        engine::core::utf8_decode(text, index);

    return {
        .code = unit.length == 1 && unit.code == U'\uFFFD' ? 0 : unit.code,
        .next = index + unit.length,
    };
}

std::uint32_t fold(std::uint32_t codepoint) {
    if (codepoint >= 0xFF01 && codepoint <= 0xFF5E) {
        codepoint -= 0xFEE0;
    }

    if (codepoint == 0x3000) {
        return ' ';
    }

    if (codepoint >= 'A' && codepoint <= 'Z') {
        codepoint += 'a' - 'A';
    }

    if (codepoint < 0x20 || codepoint == 0x7F || codepoint == 0x00AD ||
        codepoint == 0x200B || codepoint == 0x200C || codepoint == 0x200D ||
        codepoint == 0x2060 || codepoint == 0xFEFF ||
        (codepoint >= 0x0300 && codepoint <= 0x036F) ||
        (codepoint >= 0x20D0 && codepoint <= 0x20FF) ||
        (codepoint >= 0xFE00 && codepoint <= 0xFE0F)) {
        return 0;
    }

    return codepoint;
}

std::uint16_t leet(std::uint32_t codepoint) {
    switch (codepoint) {
    case '0':
        return 'o';
    case '1':
        return 'i';
    case '2':
        return 'z';
    case '3':
        return 'e';
    case '4':
        return 'a';
    case '5':
        return 's';
    case '6':
        return 'g';
    case '7':
        return 't';
    case '8':
        return 'b';
    case '9':
        return 'g';
    case '@':
        return 'a';
    case '$':
        return 's';
    case '!':
        return 'i';
    case '|':
        return 'l';
    default:
        return static_cast<std::uint16_t>(codepoint);
    }
}

bool is_word_codepoint(std::uint32_t codepoint) {
    return (codepoint >= 'a' && codepoint <= 'z') ||
           (codepoint >= 0x3040 && codepoint <= 0x30FF) ||
           (codepoint >= 0x3400 && codepoint <= 0x4DBF) ||
           (codepoint >= 0x4E00 && codepoint <= 0x9FFF) ||
           (codepoint >= 0xAC00 && codepoint <= 0xD7AF) ||
           (codepoint >= 0xF900 && codepoint <= 0xFAFF);
}

std::string loose_form(std::string_view text) {
    std::string out;
    std::size_t index = 0;

    while (index < text.size()) {
        const folded_unit unit = decode_unit(text, index);
        index = unit.next;

        const std::uint32_t codepoint = fold(unit.code);

        if (codepoint == 0) {
            continue;
        }

        if (codepoint == ' ' || codepoint == '\t') {
            if (!out.empty() && out.back() != ' ') {
                out.push_back(' ');
            }

            continue;
        }

        engine::core::utf8::utf8_append(out, static_cast<char32_t>(codepoint));
    }

    return out;
}

std::string compact_form(std::string_view text) {
    std::string out;
    std::size_t index = 0;

    while (index < text.size()) {
        const folded_unit unit = decode_unit(text, index);
        index = unit.next;

        const std::uint32_t codepoint = fold(unit.code);

        if (codepoint == 0) {
            continue;
        }

        const std::uint16_t mapped = leet(codepoint);

        if (is_word_codepoint(mapped)) {
            engine::core::utf8::utf8_append(out, static_cast<char32_t>(mapped));
        }
    }

    return out;
}

std::string collapse_repeats(std::string_view text) {
    std::string out;

    for (const char ch : text) {
        if (out.empty() || out.back() != ch) {
            out.push_back(ch);
        }
    }

    return out;
}

bool is_ascii_term(std::string_view term) {
    return std::ranges::none_of(
        term, [](char ch) { return static_cast<unsigned char>(ch) >= 0x80; });
}

bool boundary_ok(std::string_view text, std::size_t position,
                 std::size_t length) {
    if (position > 0) {
        const char before = text.at(position - 1);

        if (before >= 'a' && before <= 'z') {
            return false;
        }
    }

    const std::size_t after = position + length;

    if (after < text.size()) {
        const char next = text.at(after);

        if (next >= 'a' && next <= 'z') {
            return false;
        }
    }

    return true;
}

bool contains_term(std::string_view compact, std::string_view collapsed,
                   std::string_view term) {
    if (is_ascii_term(term)) {
        std::size_t position = 0;

        while ((position = compact.find(term, position)) !=
               std::string_view::npos) {
            if (boundary_ok(compact, position, term.size())) {
                return true;
            }

            ++position;
        }

        return false;
    }

    if (compact.find(term) != std::string_view::npos) {
        return true;
    }

    return collapsed.find(term) != std::string_view::npos;
}

/// The bucketed term tables, built once on first use; they never change, so a
/// scan only reads this shared instance.
const word_buckets &shared_word_buckets() {
    static const word_buckets instance = [] {
        word_buckets built;

        for (const std::string_view word : prohibited_words) {
            built.prohibited.at(static_cast<unsigned char>(word.front()))
                .push_back(word);
        }

        for (const std::string_view word : advertisement_words) {
            built.advertisement.at(static_cast<unsigned char>(word.front()))
                .push_back(word);
        }

        return built;
    }();

    return instance;
}

bool matches_any(std::string_view compact, std::string_view collapsed,
                 const std::array<std::vector<std::string_view>, 256> &terms) {
    std::array<bool, 256> present{};

    for (const char unit : compact) {
        present.at(static_cast<unsigned char>(unit)) = true;
    }

    for (const char unit : collapsed) {
        present.at(static_cast<unsigned char>(unit)) = true;
    }

    for (std::size_t lead = 0; lead < present.size(); ++lead) {
        if (!present.at(lead)) {
            continue;
        }

        for (std::string_view term : terms.at(lead)) {
            if (contains_term(compact, collapsed, term)) {
                return true;
            }
        }
    }

    return false;
}

bool looks_like_phone(std::string_view text) {
    const std::size_t size = text.size();

    for (std::size_t start = 0; start < size; ++start) {
        if (text.at(start) < '0' || text.at(start) > '9') {
            continue;
        }

        const char first = text.at(start);
        char second = 0;
        std::size_t digits = 0;
        std::size_t index = start;

        while (index < size) {
            const char ch = text.at(index);

            if (ch >= '0' && ch <= '9') {
                if (digits == 1) {
                    second = ch;
                }

                ++digits;
            } else if (ch != ' ' && ch != '-' && ch != '.' && ch != '(' &&
                       ch != ')' && ch != '+') {
                break;
            }

            ++index;

            if (digits > 11) {
                break;
            }
        }

        if (digits == 11 && first == '1' && second >= '3' && second <= '9') {
            return true;
        }

        start = index - 1;
    }

    return false;
}

bool looks_like_email(std::string_view text) {
    for (std::size_t at = text.find('@'); at != std::string_view::npos;
         at = text.find('@', at + 1)) {
        std::size_t left = at;

        while (left > 0) {
            const char ch = text.at(left - 1);

            const bool allowed =
                (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                ch == '.' || ch == '_' || ch == '%' || ch == '+' || ch == '-';

            if (!allowed) {
                break;
            }

            --left;
        }

        if (left == at) {
            continue;
        }

        const std::size_t dot = text.find('.', at + 1);

        if (dot == std::string_view::npos) {
            continue;
        }

        std::size_t letters = 0;

        for (std::size_t index = dot + 1; index < text.size(); ++index) {
            const char ch = text.at(index);

            if (ch >= 'a' && ch <= 'z') {
                ++letters;
                continue;
            }

            break;
        }

        if (letters >= 2) {
            return true;
        }
    }

    return false;
}

bool looks_like_domain(std::string_view text) {
    if (text.find("http://") != std::string_view::npos ||
        text.find("https://") != std::string_view::npos ||
        text.find("www.") != std::string_view::npos ||
        text.find("t.me/") != std::string_view::npos ||
        text.find("wa.me/") != std::string_view::npos) {
        return true;
    }

    for (std::size_t dot = text.find('.'); dot != std::string_view::npos;
         dot = text.find('.', dot + 1)) {
        std::size_t label = dot;
        std::size_t label_length = 0;

        while (label > 0) {
            const char ch = text.at(label - 1);

            if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                ch == '-') {
                ++label_length;
                --label;
                continue;
            }

            break;
        }

        if (label_length < 2) {
            continue;
        }

        std::size_t end = dot + 1;
        std::string_view tld;

        while (end < text.size()) {
            const char ch = text.at(end);

            if (ch >= 'a' && ch <= 'z') {
                ++end;
                continue;
            }

            break;
        }

        tld = text.substr(dot + 1, end - dot - 1);

        if (std::ranges::any_of(link_domains, [tld](std::string_view domain) {
                return tld == domain;
            })) {
            return true;
        }
    }

    return false;
}
} // namespace

moderation_result review_chat(std::string_view text) {
    moderation_result result;

    if (text.empty()) {
        return result;
    }

    const std::string_view scan = text.substr(0, moderation_scan_limit);

    const std::string loose = loose_form(scan);
    const std::string compact = compact_form(scan);
    const std::string collapsed = collapse_repeats(compact);

    const word_buckets &words = shared_word_buckets();

    if (matches_any(compact, collapsed, words.prohibited)) {
        result.blocked = true;
        result.category = moderation_category::ProhibitedWord;
        return result;
    }

    if (matches_any(compact, collapsed, words.advertisement)) {
        result.blocked = true;
        result.category = moderation_category::Advertisement;
        return result;
    }

    if (looks_like_phone(loose) || looks_like_email(loose) ||
        looks_like_domain(loose)) {
        result.blocked = true;
        result.category = moderation_category::Link;
    }

    return result;
}
} // namespace manotete::game::net
