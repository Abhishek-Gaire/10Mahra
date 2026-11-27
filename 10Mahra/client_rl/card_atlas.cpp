// client_rl/card_atlas.cpp — loads the PNG deck from client_rl/assets/cards/.
#include "card_atlas.hpp"

#include <string>

namespace nepali {
namespace rl {
namespace {

#ifdef PLATFORM_ANDROID
const char* const kDirs[] = {"cards/", "assets/cards/"};
#else
const char* const kDirs[] = {
    "client_rl/assets/cards/",
    "../client_rl/assets/cards/",
    "assets/cards/",
    "cards/",
};
#endif

bool tryLoad(const std::string& file, Texture2D& out) {
    for (const char* dir : kDirs) {
        const std::string path = std::string(dir) + file;
#ifndef PLATFORM_ANDROID
        if (!FileExists(path.c_str())) continue;
#endif
        const Texture2D texture = LoadTexture(path.c_str());
        if (texture.id != 0) {
            out = texture;
            return true;
        }
    }
    return false;
}

int faceIndex(const Card& card) {
    return static_cast<int>(card.suit) * 13 +
           (static_cast<int>(card.rank) - 2);
}

}  // namespace

bool CardAtlas::load() {
    if (loaded_) return true;
    for (int suit = 0; suit < 4; ++suit) {
        for (int rank = 2; rank <= 14; ++rank) {
            const Card card(static_cast<Suit>(suit), static_cast<Rank>(rank));
            Texture2D& texture = faces_[faceIndex(card)];
            if (!tryLoad(cardFileName(card), texture)) {
                unload();  // all-or-nothing: never mix art styles
                return false;
            }
        }
    }
    if (!tryLoad("back.png", back_)) {
        unload();
        return false;
    }
    loaded_ = true;
    return true;
}

void CardAtlas::unload() {
    for (Texture2D& texture : faces_) {
        if (texture.id != 0) UnloadTexture(texture);
        texture = Texture2D{};
    }
    if (back_.id != 0) UnloadTexture(back_);
    back_ = Texture2D{};
    loaded_ = false;
}

Texture2D CardAtlas::face(const Card& card) const {
    if (!card.valid()) return Texture2D{};
    return faces_[faceIndex(card)];
}

CardAtlas& cardAtlas() {
    static CardAtlas atlas;
    return atlas;
}

}  // namespace rl
}  // namespace nepali
