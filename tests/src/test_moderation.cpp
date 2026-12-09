#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/moderation.h"

namespace {

using manotete::game::net::moderation_category;
using manotete::game::net::review_chat;

} // namespace

TEST_CASE("moderation allows ordinary chat", "[moderation]") {
    for (const std::string text :

         {"", "今天天气不错，我们一起出去玩吧。",
          "Hello there, nice to meet you.", "版本号 1.2.3，日期 2026-11-08",
          "I live in Scunthorpe and read classic novels.",
          "The file is example.txt"}) {
        REQUIRE_FALSE(review_chat(text).blocked);
    }
}

TEST_CASE("moderation blocks direct and obfuscated words", "[moderation]") {
    for (const std::string text :

         {"傻逼", "傻 逼", "傻-逼", "傻\u200B逼", "傻傻傻逼", "ＳＨＩＴ",
          "sh1t", "f u c k", "F*U*C*K", "操你媽", "強姦"}) {
        REQUIRE(review_chat(text).blocked);
    }

    const auto word = review_chat("fuck");
    REQUIRE(word.blocked);
    REQUIRE(word.category == moderation_category::ProhibitedWord);
}

TEST_CASE("moderation blocks links, contact details and advertising",
          "[moderation]") {
    const auto url = review_chat("see https://example.com for details");
    REQUIRE(url.blocked);
    REQUIRE(url.category == moderation_category::Link);

    for (const std::string text :

         {"www.example.cn", "write to abc@example.com", "call 13800138000",
          "call 138-0013-8000", "t.me/somechannel"}) {
        REQUIRE(review_chat(text).blocked);
    }

    const auto ad = review_chat("加微信 abc123");
    REQUIRE(ad.blocked);
    REQUIRE(ad.category == moderation_category::Advertisement);

    for (const std::string text : {"扫码领取福利", "onlyfans"}) {
        REQUIRE(review_chat(text).blocked);
    }
}
