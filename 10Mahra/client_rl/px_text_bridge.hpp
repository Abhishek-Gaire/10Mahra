// client_rl/px_text_bridge.hpp — #38 for the px renderer: route Devanagari
// strings through the RAQM-baked text atlas so Nepali stays correctly shaped.
#pragma once

namespace nepali {
namespace rl {

// Installs px::setTextTexProvider(). Safe to call once at startup.
void installPxTextAtlas();

}  // namespace rl
}  // namespace nepali
