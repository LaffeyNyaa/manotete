#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/script/package_parts.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace i18n = manotete::engine::i18n;
namespace file = manotete::engine::platform::file;
namespace pkg = manotete::game::script;

using namespace manotete::game::data;
using manotete::tests::localized;
using manotete::tests::message_named;
using manotete::tests::temp_dir;
using manotete::tests::write_file;
} // namespace

TEST_CASE("script package pieces export, import and fail",
          "[script][package]") {
    SECTION("a failure carries the localized reason") {
        const pkg::package_result plain =
            pkg::fail(i18n::key::scriptErrorAsset);

        REQUIRE_FALSE(plain.ok);
        REQUIRE(plain.error == localized(i18n::key::scriptErrorAsset));

        const pkg::package_result named =
            pkg::fail_named(i18n::key::scriptErrorNameTaken, "Story");

        REQUIRE(named.error ==
                message_named(i18n::key::scriptErrorNameTaken, "Story"));
    }

    SECTION("bytes land with the directories their path names") {
        const temp_dir temp;
        const std::string nested = temp.path() + "/deep/deeper/blob.bin";
        const std::vector<std::uint8_t> payload{1, 2, 3};

        REQUIRE(pkg::write_bytes(nested, payload));
        REQUIRE(file::file_io::read(nested) == payload);

        write_file(temp.path() + "/file", "not a directory");

        REQUIRE_FALSE(pkg::write_bytes(temp.path() + "/file/child", {9}));
    }

    SECTION("find_map answers only for a stored id") {
        const temp_dir temp;
        store data(temp.path());
        map &stored = data.map_create();
        stored.id = "Campus";

        REQUIRE(pkg::find_map(data, "Campus") == &stored);
        REQUIRE(pkg::find_map(data, "campus") == nullptr);
        REQUIRE(pkg::find_map(data, "") == nullptr);
    }
}
