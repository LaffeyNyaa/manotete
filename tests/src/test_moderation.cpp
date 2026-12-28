#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/moderation.h"

namespace {
using manotete::game::net::moderation;
using manotete::game::net::moderation_category;
} // namespace

TEST_CASE("moderation separates ordinary chat from blocked content",
          "[moderation]") {
    SECTION("ordinary chat passes") {
        for (const std::string text : {
                 "",
                 "今天天气不错，我们一起出去玩吧。",
                 "Hello there, nice to meet you.",
                 "版本号 1.2.3，日期 2026-11-08",
                 "I live in Scunthorpe.",
                 "The file is example.txt",
             }) {
            REQUIRE_FALSE(moderation::review_chat(text).blocked);
        }
    }

    SECTION("direct and obfuscated words are blocked") {
        for (const std::string text : {
                 "傻逼",
                 "傻 逼",
                 "傻-逼",
                 "傻\u200B逼",
                 "傻傻傻逼",
                 "ＳＨＩＴ",
                 "sh1t",
                 "f u c k",
                 "F*U*C*K",
                 "操你媽",
                 "強姦",
             }) {
            REQUIRE(moderation::review_chat(text).blocked);
        }

        REQUIRE(moderation::review_chat("fuck").category ==
                moderation_category::ProhibitedWord);
    }

    SECTION("links, contact details and advertising are refused") {
        for (const std::string text : {
                 "see https://example.com for details",
                 "www.example.cn",
                 "write to abc@example.com",
                 "call 13800138000",
                 "call 138-0013-8000",
                 "t.me/somechannel",
                 "扫码领取福利",
                 "onlyfans",
             }) {
            REQUIRE(moderation::review_chat(text).blocked);
        }

        REQUIRE(moderation::review_chat("see https://example.com for details")
                    .category == moderation_category::Link);

        REQUIRE(moderation::review_chat("加微信 abc123").category ==
                moderation_category::Advertisement);
    }
}
