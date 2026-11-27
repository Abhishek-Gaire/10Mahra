// client_rl/i18n.hpp — #28: the browser client's two-language string table.
//
// These strings are baked into the shaped-text atlas by
// tools/gen_text_atlas.py (#38), so Devanagari conjuncts and matras render
// correctly without a runtime shaping engine.
#pragma once

#include <string>

namespace nepali {
namespace rl {

const std::string& tr(const std::string& language, const std::string& key);

}  // namespace rl
}  // namespace nepali
