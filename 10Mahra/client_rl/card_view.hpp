// client_rl/card_view.hpp — #28: the HTML client's card art, hand fan and
// rotated four-seat trick area, drawn with raylib shapes (no image assets).
#pragma once

#include <vector>

#include <raylib.h>

#include "card.hpp"
#include "client_state.hpp"

namespace nepali {
namespace rl {

struct CardHit {
    Card card;
    Rectangle rect;
    float rotation = 0;
    bool playable = false;
    bool hinted = false;
};

// Fan geometry only; drawing is separate so the app can hit-test first.
std::vector<CardHit> handHits(const ClientState& state);

void drawSuit(Vector2 center, float size, Suit suit, Color tint, float rotation);
void drawCard(Font font, const Card& card, Rectangle rec, float rotation,
              bool dimmed, bool hinted);
void drawCardBack(Rectangle rec, float rotation);

// Felt, scoreboard, trump badge, hidden-hand counts, trick slots and our fan.
void drawTable(Font font, const ClientState& state);

}  // namespace rl
}  // namespace nepali
