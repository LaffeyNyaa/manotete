#include "mano/game/net/moderation.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace mano::game::net {
namespace {

constexpr std::string_view prohibited_words[] = {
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

constexpr std::string_view advertisement_words[] = {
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

constexpr std::string_view link_domains[] = {
    "com", "cn",  "net", "org", "io",   "me",   "cc",   "tv",
    "top", "xyz", "vip", "gg",  "link", "shop", "site", "app",
};

std::uint32_t decode_utf8(std::string_view text, std::size_t &index) {
    const unsigned char lead = static_cast<unsigned char>(text[index]);

    if (lead < 0x80) {
        ++index;

        return lead;
    }

    std::uint32_t length = 0;
    std::uint32_t codepoint = 0;

    if (lead >= 0xC2 && lead <= 0xDF) {
        length = 2;
        codepoint = lead & 0x1F;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        length = 3;
        codepoint = lead & 0x0F;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        length = 4;
        codepoint = lead & 0x07;
    } else {
        ++index;

        return 0;
    }

    if (index + length > text.size()) {
        ++index;

        return 0;
    }

    for (std::uint32_t offset = 1; offset < length; ++offset) {
        const unsigned char next =
            static_cast<unsigned char>(text[index + offset]);

        if ((next & 0xC0) != 0x80) {
            ++index;

            return 0;
        }

        codepoint = (codepoint << 6) | (next & 0x3F);
    }

    index += length;

    return codepoint;
}

void append_utf8(std::string &out, std::uint32_t codepoint) {
    if (codepoint < 0x80) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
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
        const std::uint32_t codepoint = fold(decode_utf8(text, index));

        if (codepoint == 0) {
            continue;
        }

        if (codepoint == ' ' || codepoint == '\t') {
            if (!out.empty() && out.back() != ' ') {
                out.push_back(' ');
            }

            continue;
        }

        append_utf8(out, codepoint);
    }

    return out;
}

std::string compact_form(std::string_view text) {
    std::string out;
    std::size_t index = 0;

    while (index < text.size()) {
        const std::uint32_t codepoint = fold(decode_utf8(text, index));

        if (codepoint == 0) {
            continue;
        }

        const std::uint16_t mapped = leet(codepoint);

        if (is_word_codepoint(mapped)) {
            append_utf8(out, mapped);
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
    for (const char ch : term) {
        if (static_cast<unsigned char>(ch) >= 0x80) {
            return false;
        }
    }

    return true;
}

bool boundary_ok(const std::string &text, std::size_t position,
                 std::size_t length) {
    if (position > 0) {
        const char before = text[position - 1];

        if (before >= 'a' && before <= 'z') {
            return false;
        }
    }

    const std::size_t after = position + length;

    if (after < text.size()) {
        const char next = text[after];

        if (next >= 'a' && next <= 'z') {
            return false;
        }
    }

    return true;
}

bool contains_term(const std::string &compact, const std::string &collapsed,
                   std::string_view term) {
    if (is_ascii_term(term)) {
        std::size_t position = 0;

        while ((position = compact.find(term, position)) != std::string::npos) {
            if (boundary_ok(compact, position, term.size())) {
                return true;
            }

            ++position;
        }

        return false;
    }

    if (compact.find(term) != std::string::npos) {
        return true;
    }

    return collapsed.find(term) != std::string::npos;
}

bool matches_any(const std::string &compact, const std::string &collapsed,
                 const auto &words) {
    for (std::string_view word : words) {
        if (contains_term(compact, collapsed, word)) {
            return true;
        }
    }

    return false;
}

bool looks_like_phone(std::string_view text) {
    const std::size_t size = text.size();

    for (std::size_t start = 0; start < size; ++start) {
        if (text[start] < '0' || text[start] > '9') {
            continue;
        }

        const char first = text[start];
        char second = 0;
        std::size_t digits = 0;
        std::size_t index = start;

        while (index < size) {
            const char ch = text[index];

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
            const char ch = text[left - 1];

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
            const char ch = text[index];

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
            const char ch = text[label - 1];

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
            const char ch = text[end];

            if (ch >= 'a' && ch <= 'z') {
                ++end;
                continue;
            }

            break;
        }

        tld = text.substr(dot + 1, end - dot - 1);

        for (std::string_view domain : link_domains) {
            if (tld == domain) {
                return true;
            }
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

    const std::string loose = loose_form(text);
    const std::string compact = compact_form(text);
    const std::string collapsed = collapse_repeats(compact);

    if (matches_any(compact, collapsed, prohibited_words)) {
        result.blocked = true;
        result.category = moderation_category::ProhibitedWord;

        return result;
    }

    if (matches_any(compact, collapsed, advertisement_words)) {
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

} // namespace mano::game::net
