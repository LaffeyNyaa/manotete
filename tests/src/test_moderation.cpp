#include "mano/game/net/moderation.h"

#include <catch2/catch_test_macros.hpp>

namespace {

using mano::game::net::moderation_category;
using mano::game::net::review_chat;

} // namespace

TEST_CASE("moderation allows ordinary chat", "[moderation]") {
    REQUIRE_FALSE(review_chat("").blocked);
    REQUIRE_FALSE(review_chat("今天天气不错，我们一起出去玩吧。").blocked);
    REQUIRE_FALSE(review_chat("Hello there, nice to meet you.").blocked);
    REQUIRE_FALSE(review_chat("版本号 1.2.3，日期 2026-11-08").blocked);

    REQUIRE_FALSE(
        review_chat("I live in Scunthorpe and read classic novels.").blocked);

    REQUIRE_FALSE(review_chat("The file is example.txt").blocked);
}

TEST_CASE("moderation blocks direct and obfuscated words", "[moderation]") {
    REQUIRE(review_chat("傻逼").blocked);
    REQUIRE(review_chat("傻 逼").blocked);
    REQUIRE(review_chat("傻-逼").blocked);
    REQUIRE(review_chat("傻\u200B逼").blocked);
    REQUIRE(review_chat("傻傻傻逼").blocked);
    REQUIRE(review_chat("ＳＨＩＴ").blocked);
    REQUIRE(review_chat("sh1t").blocked);
    REQUIRE(review_chat("f u c k").blocked);
    REQUIRE(review_chat("F*U*C*K").blocked);
    REQUIRE(review_chat("操你媽").blocked);
    REQUIRE(review_chat("強姦").blocked);
}

TEST_CASE("moderation blocks links and contact details", "[moderation]") {
    const auto url = review_chat("see https://example.com for details");
    REQUIRE(url.blocked);
    REQUIRE(url.category == moderation_category::Link);

    REQUIRE(review_chat("www.example.cn").blocked);
    REQUIRE(review_chat("write to abc@example.com").blocked);
    REQUIRE(review_chat("call 13800138000").blocked);
    REQUIRE(review_chat("call 138-0013-8000").blocked);
    REQUIRE(review_chat("t.me/somechannel").blocked);
}

TEST_CASE("moderation blocks advertising", "[moderation]") {
    const auto ad = review_chat("加微信 abc123");
    REQUIRE(ad.blocked);
    REQUIRE(ad.category == moderation_category::Advertisement);

    REQUIRE(review_chat("扫码领取福利").blocked);
    REQUIRE(review_chat("onlyfans").blocked);
}

TEST_CASE("moderation maps word hits to the word category", "[moderation]") {
    const auto word = review_chat("fuck");
    REQUIRE(word.blocked);
    REQUIRE(word.category == moderation_category::ProhibitedWord);
}
