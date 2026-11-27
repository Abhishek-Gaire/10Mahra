// client_rl/card_view.hpp — #28: the HTML client's card art, hand fan and
// rotated four-seat trick area, drawn with raylib shapes (no image assets).
#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include <raylib.h>

#include "anim.hpp"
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

// #21: rotation-aware hit test for a fanned card, with optional padding for
// finger taps (the fan overlaps by ~27%).
bool cardHitTest(const CardHit& hit, Vector2 point, float pad = 0.0f);

// #6: outline the card currently chosen by keyboard/gamepad navigation.
void drawCardFocus(const CardHit& hit, Color tint);

void drawSuit(Vector2 center, float size, Suit suit, Color tint, float rotation);
void drawCard(Font font, const Card& card, Rectangle rec, float rotation,
              bool dimmed, bool hinted);
void drawCardBack(Rectangle rec, float rotation);

// #1: smooth 0..1 pulse driven by the raylib clock, shared by the seat glow
// and the "YOUR TURN" banner so they breathe in sync.
float turnPulse();

// #18: geometry of everything visible on the table, as animatable poses.
// Hidden hands use "back:seat:index" keys — no private card ids (#25).
std::vector<Pose> tablePoses(const ClientState& state);

// Build tweens for one host event. `before` was captured before state.apply(),
// `state` is the settled result, `speedScale` comes from the speed setting and
// `maxSeconds` is the event's pacing window so animations finish in time.
void planAnimations(Timeline& timeline, const nlohmann::json& ev,
                    const ClientState& state, const std::vector<Pose>& before,
                    float speedScale, double maxSeconds);

// Felt, scoreboard, trump badge, hidden-hand counts, trick slots and our fan.
// Cards with a running tween are omitted; drawAnimated() paints them instead.
void drawTable(Font font, const ClientState& state, const Timeline& timeline);
void drawAnimated(Font font, const Timeline& timeline);

}  // namespace rl
}  // namespace nepali
