#include "manotete/game/net/moderation.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"

// Compiled word buckets and link heuristics mirror the host's review rules:
// ASCII folding, leet substitution, repeat collapsing and zero-width removal
// happen before any bucket lookup, so a word cannot be smuggled by spacing or
// homoglyph punctuation.
#define MANO_MODERATION_SCAN_LIMIT 8192U

static const char *const PROHIBITED_WORDS[] = {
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

static const size_t PROHIBITED_WORDS_count =
    sizeof(PROHIBITED_WORDS) / sizeof(PROHIBITED_WORDS[0]);

static const char *const ADVERTISEMENT_WORDS[] = {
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

static const size_t ADVERTISEMENT_WORDS_count =
    sizeof(ADVERTISEMENT_WORDS) / sizeof(ADVERTISEMENT_WORDS[0]);

static const char *const LINK_DOMAINS[] = {
    "com", "cn",  "net", "org", "io",   "me",   "cc",   "tv",
    "top", "xyz", "vip", "gg",  "link", "shop", "site", "app",
};

static const size_t LINK_DOMAINS_count =
    sizeof(LINK_DOMAINS) / sizeof(LINK_DOMAINS[0]);

static uint32_t fold(uint32_t code) {
    if (code >= 0xFF01U && code <= 0xFF5EU) {
        code -= 0xFEE0U;
    }

    if (code == 0x3000U) {
        return ' ';
    }

    if (code >= 'A' && code <= 'Z') {
        code += (uint32_t)('a' - 'A');
    }

    if (code < 0x20U || code == 0x7FU || code == 0x00ADU || code == 0x200BU ||
        code == 0x200CU || code == 0x200DU || code == 0x2060U ||
        code == 0xFEFFU || (code >= 0x0300U && code <= 0x036FU) ||
        (code >= 0x20D0U && code <= 0x20FFU) ||
        (code >= 0xFE00U && code <= 0xFE0FU)) {
        return 0U;
    }

    return code;
}

static uint32_t leet(uint32_t code) {
    switch (code) {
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
        return code;
    }
}

static bool is_word_codepoint(uint32_t code) {
    return (code >= 'a' && code <= 'z') ||
           (code >= 0x3040U && code <= 0x30FFU) ||
           (code >= 0x3400U && code <= 0x4DBFU) ||
           (code >= 0x4E00U && code <= 0x9FFFU) ||
           (code >= 0xAC00U && code <= 0xD7AFU) ||
           (code >= 0xF900U && code <= 0xFAFFU);
}

// Builds one folded UTF-8 form of `text`. `compact` keeps only word code points
// after leet mapping; `loose` keeps spaces and ordinary characters for link
// heuristics; `collapsed` drops consecutive duplicate code points.
static void fold_forms(const char *text, size_t size, char **out_loose,
                       char **out_compact, char **out_collapsed) {
    char *loose = malloc(size + 1U);
    char *compact = malloc(size + 1U);
    char *collapsed = malloc(size + 1U);

    if (loose == NULL || compact == NULL || collapsed == NULL) {
        free(loose);
        free(compact);
        free(collapsed);
        *out_loose = NULL;
        *out_compact = NULL;
        *out_collapsed = NULL;
        return;
    }

    size_t loose_used = 0U;
    size_t compact_used = 0U;
    size_t collapsed_used = 0U;
    uint32_t last_compact = 0U;

    for (size_t offset = 0U; offset < size;) {
        const mano_utf8_codepoint_t unit = mano_utf8_decode(text, size, offset);
        offset += unit.length;

        const uint32_t code =
            unit.length == 1U && unit.code == 0xFFFDU ? 0U : fold(unit.code);

        if (code == 0U) {
            continue;
        }

        if (code == ' ' || code == '\t') {
            if (loose_used != 0U && loose[loose_used - 1U] != ' ') {
                loose[loose_used++] = ' ';
            }

            continue;
        }

        char encoded[4];
        const size_t loose_bytes = mano_utf8_encode(code, encoded);

        if (loose_used + loose_bytes <= size) {
            memcpy(loose + loose_used, encoded, loose_bytes);
            loose_used += loose_bytes;
        }

        const uint32_t mapped = leet(code);

        if (!is_word_codepoint(mapped)) {
            continue;
        }

        const size_t compact_bytes = mano_utf8_encode(mapped, encoded);

        if (compact_used + compact_bytes <= size) {
            memcpy(compact + compact_used, encoded, compact_bytes);
            compact_used += compact_bytes;
        }

        if (mapped != last_compact && collapsed_used + compact_bytes <= size) {
            memcpy(collapsed + collapsed_used, encoded, compact_bytes);
            collapsed_used += compact_bytes;
            last_compact = mapped;
        }
    }

    loose[loose_used] = '\0';
    compact[compact_used] = '\0';
    collapsed[collapsed_used] = '\0';
    *out_loose = loose;
    *out_compact = compact;
    *out_collapsed = collapsed;
}

static bool ascii_term(const char *term) {
    for (size_t index = 0U; term[index] != '\0'; ++index) {
        if ((unsigned char)term[index] >= 0x80U) {
            return false;
        }
    }

    return true;
}

static bool boundary_ok(const char *text, size_t size, size_t position,
                        size_t length) {
    if (position > 0U && text[position - 1U] >= 'a' &&
        text[position - 1U] <= 'z') {
        return false;
    }

    if (position + length < size && text[position + length] >= 'a' &&
        text[position + length] <= 'z') {
        return false;
    }

    return true;
}

static bool contains_term(const char *compact, const char *collapsed,
                          const char *term) {
    const size_t term_size = strlen(term);

    if (term_size == 0U) {
        return false;
    }

    if (ascii_term(term)) {
        const char *found = strstr(compact, term);

        while (found != NULL) {
            if (boundary_ok(compact, strlen(compact), (size_t)(found - compact),
                            term_size)) {
                return true;
            }

            found = strstr(found + 1U, term);
        }

        return false;
    }

    return strstr(compact, term) != NULL || strstr(collapsed, term) != NULL;
}

static bool matches_any(const char *compact, const char *collapsed,
                        const char *const *terms, size_t count) {
    for (size_t index = 0U; index < count; ++index) {
        if (contains_term(compact, collapsed, terms[index])) {
            return true;
        }
    }

    return false;
}

static mano_status_t looks_like_phone(const char *text) {
    const size_t size = strlen(text);

    for (size_t start = 0U; start < size; ++start) {
        if (text[start] < '0' || text[start] > '9') {
            continue;
        }

        size_t digits = 0U;
        char second = '\0';
        size_t index = start;

        while (index < size && digits <= 11U) {
            const char ch = text[index];

            if (ch >= '0' && ch <= '9') {
                if (digits == 1U) {
                    second = ch;
                }

                ++digits;
            } else if (ch != ' ' && ch != '-' && ch != '.' && ch != '(' &&
                       ch != ')' && ch != '+') {
                break;
            }

            ++index;
        }

        if (digits == 11U && text[start] == '1' && second >= '3' &&
            second <= '9') {
            return MANO_OK;
        }

        start = index > start ? index - 1U : start;
    }

    return MANO_ERR_INVALID;
}

static mano_status_t looks_like_email(const char *text) {
    for (const char *at = strchr(text, '@'); at != NULL;
         at = strchr(at + 1U, '@')) {
        size_t left = (size_t)(at - text);

        while (left > 0U) {
            const char ch = text[left - 1U];

            if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                  ch == '.' || ch == '_' || ch == '%' || ch == '+' ||
                  ch == '-')) {
                break;
            }

            --left;
        }

        if (left == (size_t)(at - text)) {
            continue;
        }

        const char *dot = strchr(at + 1U, '.');

        if (dot == NULL) {
            continue;
        }

        size_t letters = 0U;

        for (const char *p = dot + 1U; *p != '\0'; ++p) {
            if (*p >= 'a' && *p <= 'z') {
                ++letters;
            } else {
                break;
            }
        }

        if (letters >= 2U) {
            return MANO_OK;
        }
    }

    return MANO_ERR_INVALID;
}

static mano_status_t looks_like_domain(const char *text) {
    if (strstr(text, "http://") != NULL || strstr(text, "https://") != NULL ||
        strstr(text, "www.") != NULL || strstr(text, "t.me/") != NULL ||
        strstr(text, "wa.me/") != NULL) {
        return MANO_OK;
    }

    for (const char *dot = strchr(text, '.'); dot != NULL;
         dot = strchr(dot + 1U, '.')) {
        size_t label = 0U;

        for (const char *p = dot; p > text; --p) {
            const char ch = p[-1];

            if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                  ch == '-')) {
                break;
            }

            ++label;
        }

        if (label < 2U) {
            continue;
        }

        size_t tld = 0U;

        for (const char *p = dot + 1U; *p != '\0' && *p >= 'a' && *p <= 'z';
             ++p) {
            ++tld;
        }

        for (size_t index = 0U; index < LINK_DOMAINS_count; ++index) {
            if (strlen(LINK_DOMAINS[index]) == tld &&
                memcmp(dot + 1U, LINK_DOMAINS[index], tld) == 0) {
                return MANO_OK;
            }
        }
    }

    return MANO_ERR_INVALID;
}

mano_moderation_result_t mano_moderation_review_chat(const char *text,
                                                     size_t size) {
    mano_moderation_result_t result = {false, MANO_MODERATION_NONE};

    if (text == NULL || size == 0U) {
        return result;
    }

    const size_t scan =
        size < MANO_MODERATION_SCAN_LIMIT ? size : MANO_MODERATION_SCAN_LIMIT;

    char *loose = NULL;
    char *compact = NULL;
    char *collapsed = NULL;
    fold_forms(text, scan, &loose, &compact, &collapsed);

    if (compact != NULL && collapsed != NULL) {
        if (matches_any(compact, collapsed, PROHIBITED_WORDS,
                        PROHIBITED_WORDS_count)) {
            result.blocked = true;
            result.category = MANO_MODERATION_PROHIBITED_WORD;
        } else if (matches_any(compact, collapsed, ADVERTISEMENT_WORDS,
                               ADVERTISEMENT_WORDS_count)) {
            result.blocked = true;
            result.category = MANO_MODERATION_ADVERTISEMENT;
        } else if (loose != NULL && (looks_like_phone(loose) == MANO_OK ||
                                     looks_like_email(loose) == MANO_OK ||
                                     looks_like_domain(loose))) {
            result.blocked = true;
            result.category = MANO_MODERATION_LINK;
        }
    }

    free(loose);
    free(compact);
    free(collapsed);
    return result;
}
