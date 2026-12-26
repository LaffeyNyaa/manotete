#include <string>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script_parser.h"
#include "manotete/game/data/storage.h"

namespace manotete::game::data {
void storage_io::load_scripts(store &data) {
    const std::string directory = engine::platform::file::join(
        {.directory = data.user_dir(), .name = "scripts"});

    for (const std::string &entry : engine::platform::file::file_io::entries(
             directory, "*",
             engine::platform::file::entry_filter::Directories)) {
        detail::script_parser::parse_script(
            data,
            engine::platform::file::join(
                {.directory = directory, .name = entry}),
            entry);
    }
}
} // namespace manotete::game::data
