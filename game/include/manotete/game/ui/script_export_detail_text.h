#ifndef MANOTETE_GAME_UI_SCRIPT_EXPORT_DETAIL_TEXT_H
#define MANOTETE_GAME_UI_SCRIPT_EXPORT_DETAIL_TEXT_H

#include <string>

#include "manotete/game/ui/label_cache.h"
#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::script_export {
/// The detail line is constant for a whole job, so it is formatted once per
/// chosen setting and language instead of on every frame of the export.
class script_export_detail_text {
  public:
    /// The detail line for one chosen resolution and frame rate.
    /// @param chosen Settings the running job was started with.
    /// @return Borrowed text, valid until the next language or settings change.
    /// @throws std::bad_alloc when formatting the line allocates.
    static const std::string &text(const video::export_job::settings &chosen);

  private:
    /// The one cache the dialog reads from.
    /// @return Borrowed cache instance.
    static script_export_detail_text &instance();

    label_cache cache;
};
} // namespace manotete::game::ui::script_export

#endif // MANOTETE_GAME_UI_SCRIPT_EXPORT_DETAIL_TEXT_H
