// client_rl/card_view.hpp — layout + hit testing + tween poses for the table.
// Drawing lives in px/px_ui.cpp; this header has no renderer dependency.
#pragma once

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

// #18: geometry of everything visible on the table, as animatable poses.
// Hidden hands use "back:seat:index" keys — no private card ids (#25).
std::vector<Pose> tablePoses(const ClientState& state);

// Dealing pace, in seconds at 1x speed (the Slow/Fast setting scales all of it).
// First deal: 5 cards per seat, one card at a time round the table, 3 s in total.
// After trump: the other 8 per seat go out as two batches of 4 (four cards to
// each player in turn), 2 s per batch = 4 s in total.
constexpr float kDealFirstSeconds = 3.0f;
constexpr float kDealBatchSeconds = 2.0f;
constexpr float kDealFlightSeconds = 0.45f;  // one card, dealer -> its slot
constexpr float kDealSettleSeconds = 0.2f;   // pause after the last card lands

// Seconds (1x) the event's deal animation lasts; 0 for any non-deal event.
float dealSeconds(const nlohmann::json& ev);
// When the k-th card of a deal leaves the dealer (seconds, 1x). First deal:
// k = round * 4 + turn. Later deals: k = batch * 16 + turn * 4 + card. Shared
// by the tweens and the deal sounds so they stay in step.
float dealLaunchOffset(bool firstDeal, int k);

// Build tweens for one host event. `before` was captured before state.apply(),
// `state` is the settled result, `speedScale` comes from the speed setting and
// `maxSeconds` is the event's pacing window so animations finish in time.
void planAnimations(Timeline& timeline, const nlohmann::json& ev,
                    const ClientState& state, const std::vector<Pose>& before,
                    float speedScale, double maxSeconds);

}  // namespace rl
}  // namespace nepali
