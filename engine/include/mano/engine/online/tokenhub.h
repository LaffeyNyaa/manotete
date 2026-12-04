#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "mano/engine/inference/bridge.h"

namespace mano::engine::online {

/** Provider id of the mainland TokenHub translation site. The international
    site uses another host and does not accept this site's API keys. */
inline constexpr std::string_view tokenhub_provider_id =
    "tokenhub-cn-guangzhou";

/** Lightweight translation model of the TokenHub service. */
inline constexpr std::string_view tokenhub_mt_model_id = "hy-mt3-lite";

/** Balanced translation model of the TokenHub service. */
inline constexpr std::string_view tokenhub_mt_plus_model_id = "hy-mt3-plus";

/** Highest quality translation model of the TokenHub service. */
inline constexpr std::string_view tokenhub_mt_pro_model_id = "hy-mt3-pro";

/** Translation model ids in dropdown order, the lightweight model first. */
inline constexpr std::array<std::string_view, 3> tokenhub_mt_model_ids = {
    tokenhub_mt_model_id, tokenhub_mt_plus_model_id, tokenhub_mt_pro_model_id};

/** Translation client of the TokenHub dedicated /v1/api/translations endpoint.
 */
class tokenhub_client {
  public:
    tokenhub_client();

    ~tokenhub_client();
    tokenhub_client(const tokenhub_client &) = delete;
    tokenhub_client &operator=(const tokenhub_client &) = delete;

    /** Translates text with optional glossary terms; returns false when
        cancelled or on failure; never throws. */
    bool translate(const std::string &api_key, const std::string &model,
                   const std::string &text, const std::string &target_language,
                   const engine::inference::term *terms, std::size_t term_count,
                   const std::function<bool()> &cancelled,
                   std::string &out_text) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::engine::online
