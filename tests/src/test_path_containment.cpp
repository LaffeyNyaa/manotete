#include <cstddef>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/package_shared.h"
#include "manotete/game/data/store.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace archive = manotete::engine::platform::archive;
namespace i18n_keys = manotete::engine::i18n::key;

using namespace manotete::game::data;

using manotete::tests::localized;
using manotete::tests::temp_dir;
using manotete::tests::to_bytes;

/// One character package whose document names the voice at `voice_path` and
/// whose assets carry nothing else, so a refused import can only have come
/// from the document's own field.
struct character_package_request {
    std::string root;
    std::string voice_path;
};

std::string character_package(const character_package_request &request) {
    character stored;
    stored.id = "Evil";
    stored.name = "Evil";
    stored.voice = request.voice_path;

    const std::string entity_rel = "characters/Evil/character.json";

    nlohmann::ordered_json manifest;
    manifest.update({{"version", package_detail::version}});
    manifest.update({{"kind", "character"}});
    manifest.update({{"id", "Evil"}});
    manifest.update({{"name", "Evil"}});
    manifest.update({{"assets", {entity_rel}}});

    const std::string path = request.root + "/evil.manotetecharacter";

    const std::vector<archive::entry> entries{
        {
            .name = std::string(package_detail::manifest_name),
            .bytes = to_bytes(manifest.dump(4)),
        },
        {
            .name = std::string(package_detail::asset_prefix) + entity_rel,
            .bytes = to_bytes(model_json::character_to_json(stored).dump(4)),
        },
    };

    REQUIRE(archive::archive_io::write(path, entries));
    return path;
}
} // namespace

TEST_CASE("asset paths never resolve outside the library",
          "[data][package][security]") {
    SECTION("a document path that leaves the library resolves to nothing") {
        const temp_dir temp;
        store data(temp.path());

        REQUIRE(data.path("../x").empty());
        REQUIRE(data.path("/abs").empty());
        REQUIRE(data.path("a/../../b").empty());
        REQUIRE(data.path("C:/x").empty());
        REQUIRE_FALSE(data.path("characters/a/x.png").empty());

        REQUIRE(data.path("characters/foo/a.png") ==
                temp.path() + "/characters/foo/a.png");
    }

    SECTION("an entity folder built from an unusable id degrades to empty") {
        const temp_dir temp;
        store data(temp.path());

        character broken;
        broken.id = "..";

        REQUIRE(data.character_dir(broken).empty());
    }

    SECTION("a package whose voice escapes its own root is refused") {
        const temp_dir temp;

        const std::string path = character_package(
            {.root = temp.path(), .voice_path = "../../secret"});

        store target(temp.path() + "/target");
        std::string imported;

        const package_result result =
            package_ops::import_character(target, path, false, imported);

        REQUIRE_FALSE(result.ok);
        REQUIRE(result.error == localized(i18n_keys::packageErrorFormat));
    }

    SECTION("the same package imports once its voice stays under its root") {
        const temp_dir temp;

        const std::string path = character_package({
            .root = temp.path(),
            .voice_path = "characters/Evil/voice.ogg",
        });

        store target(temp.path() + "/target");
        std::string imported;

        REQUIRE(
            package_ops::import_character(target, path, false, imported).ok);
    }
}
