// client_rl/card_atlas.hpp — image-based card art (see CARD_ART_PLAN.md).
//
// The deck lives in client_rl/assets/cards/ as 52 PNGs named S_2.png ..
// D_A.png plus back.png. raylib's patched fopen() finds them inside the APK
// on Android; the desktop client uses the same relative paths.
#pragma once

#include <string>

#include <raylib.h>

#include <card.hpp>

namespace nepali {
namespace rl {

// Pure mapping, also used by the GL-free unit test.
inline std::string cardFileName(const Card& card) {
    if (!card.valid()) return {};
    static const char letters[] = "SHDC";  // matches Suit enum order
    return std::string(1, letters[static_cast<int>(card.suit)]) + "_" +
           card.rankString() + ".png";
}

class CardAtlas {
public:
    bool load();
    bool loaded() const { return loaded_; }
    void unload();

    Texture2D face(const Card& card) const;
    const Texture2D& back() const { return back_; }

private:
    Texture2D faces_[52]{};
    Texture2D back_{};
    bool loaded_ = false;
};

CardAtlas& cardAtlas();

}  // namespace rl
}  // namespace nepali
