#ifndef MANO_GAME_SCRIPT_PACKAGE_JSON_READER_H
#define MANO_GAME_SCRIPT_PACKAGE_JSON_READER_H

#include "manotete/engine/core/json.h"
#include "manotete/game/data/script_types.h"

/// Builds script scenes and lines out of the JSON a package manifest carries,
/// using the document's own helpers so defaults match a stored script.

/// Appends one line of a package to the scene entry it belongs to, keeping
/// only the fields the line schema defines.
/// @param line_item Read-only JSON line.
/// @param result Caller-owned document the line is added to.
/// @param scene_index Scene the line belongs to.
/// @param entry Caller-owned scene entry the line is written into.
void mano_package_json_reader_read_line(const mano_json_t *line_item,
                                        mano_script_document_t *result,
                                        int scene_index,
                                        const mano_script_scene_entry_t *entry);

/// Appends every scene the manifest lists, each named by its stored name or
/// the localized default.
/// @param scenes Read-only JSON scene array.
/// @param result Caller-owned document the scenes are added to.
void mano_package_json_reader_read_scenes(const mano_json_t *scenes,
                                          mano_script_document_t *result);

#endif // MANO_GAME_SCRIPT_PACKAGE_JSON_READER_H
