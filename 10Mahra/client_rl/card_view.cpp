// client_rl/card_view.cpp — table geometry, hit testing and tween planning.
// The px renderer draws the poses returned here; no card art or text is drawn.
#include "card_view.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "layout.hpp"
#include "theme.hpp"

namespace nepali {
namespace rl {
namespace {

constexpr float kHandW = 86.0f;
constexpr float kHandH = 124.0f;
constexpr float kOppW = 30.0f;
constexpr float kOppH = 44.0f;
constexpr float kTrickW = 72.0f;
constexpr float kTrickH = 104.0f;
constexpr Vector2 kCenter{640.0f, 350.0f};
constexpr float kTrickHold = 0.30f;  // Phase 8: pause before the sweep, at 1x speed

Vector2 rotated(Vector2 center, Vector2 local, float degrees) {
    const float r = degrees * PI / 180.0f;
    const float c = std::cos(r);
    const float s = std::sin(r);
    return {center.x + local.x * c - local.y * s,
            center.y + local.x * s + local.y * c};
}

Vector2 cardCenter(const Rectangle& rec) {
    return {rec.x + rec.width / 2.0f, rec.y + rec.height / 2.0f};
}

std::string backKey(int seat, int index) {
    return "back:" + std::to_string(seat) + ":" + std::to_string(index);
}

// The four trick slots, shared by tablePoses() and planning.
struct Slot { int seat; Vector2 pos; float rotation; };
Slot trickSlot(int seat) {
    static const Slot slots[4] = {{0, {640, 470}, 0.0f}, {1, {470, 350}, -90.0f},
                                  {2, {640, 230}, 180.0f}, {3, {810, 350}, 90.0f}};
    return slots[seat >= 0 && seat < 4 ? seat : 0];
}

Vector2 miniFanOrigin(int seat) {
    if (seat == 2) return {kCenter.x - 130, 28};  // above the felt (the table now starts at y ~58)
    if (seat == 1) return {70.0f - tableSideShift(), kCenter.y - 60};
    return {kVirtualWidth - 70.0f + tableSideShift(), kCenter.y - 60};  // seat 3: mirror of West (x = 70), outside the felt
}

bool isBackKey(const std::string& id) {
    return id.rfind("back:", 0) == 0;
}

int seatOfBackKey(const std::string& id) {   // "back:<seat>:<index>"
    return id.size() > 5 && id[5] >= '0' && id[5] <= '3' ? id[5] - '0' : -1;
}

const Pose* findPose(const std::vector<Pose>& poses, const std::string& id) {
    for (const Pose& p : poses)
        if (p.id == id) return &p;
    return nullptr;
}

void outline(const Rectangle& rec, float rotation, float thick, Color tint) {
    const Vector2 c = cardCenter(rec);
    const Vector2 tl = rotated(c, {-rec.width / 2, -rec.height / 2}, rotation);
    const Vector2 tr = rotated(c, {rec.width / 2, -rec.height / 2}, rotation);
    const Vector2 br = rotated(c, {rec.width / 2, rec.height / 2}, rotation);
    const Vector2 bl = rotated(c, {-rec.width / 2, rec.height / 2}, rotation);
    DrawLineEx(tl, tr, thick, tint);
    DrawLineEx(tr, br, thick, tint);
    DrawLineEx(br, bl, thick, tint);
    DrawLineEx(bl, tl, thick, tint);
}

}  // namespace

void drawCardFocus(const CardHit& hit, Color tint) {
    outline({hit.rect.x - 6, hit.rect.y - 6, hit.rect.width + 12, hit.rect.height + 12},
            hit.rotation, 3, tint);
}

std::vector<CardHit> handHits(const ClientState& state) {
    std::vector<CardHit> out;
    const auto& hand = state.hand();
    const int n = static_cast<int>(hand.size());
    if (n == 0) return out;

    const auto playable = state.playableCards();
    auto isPlayable = [&](const Card& c) {
        return std::find_if(playable.begin(), playable.end(), [&](const Card& p) {
                   return p == c;
               }) != playable.end();
    };

    const float spacing = kHandW * 0.73f;  // overlap = -0.27 of a card
    const float total = spacing * (n - 1) + kHandW;
    // #22: keep the fan's lowest cards clear of the gesture bar. The default
    // 18 px margin already covers part of it; capped so the fan never climbs
    // into the trick slots.
    const float safeLift = std::clamp(safeInsets().bottom - 10.0f, 0.0f, 30.0f);
    for (int i = 0; i < n; ++i) {
        const float t = (n > 1) ? (2.0f * i) / (n - 1) - 1.0f : 0.0f;
        const float angle = t * 8.0f;
        const float lift = 26.0f * (t * t - 1.0f);
        CardHit hit;
        hit.card = hand[i];
        hit.rect = {kCenter.x - total / 2.0f + i * spacing,
                    kVirtualHeight - kHandH - 18.0f + lift - safeLift, kHandW, kHandH};
        hit.rotation = angle;
        hit.playable = isPlayable(hand[i]);
        hit.hinted = !state.hintId().empty() && state.hintId() == hand[i].id();
        out.push_back(hit);
    }
    return out;
}

bool cardHitTest(const CardHit& hit, Vector2 point, float pad) {
    const Vector2 c = cardCenter(hit.rect);
    // Undo the fan rotation around the card centre, then use a plain rect test.
    const Vector2 local = rotated({0, 0}, {point.x - c.x, point.y - c.y},
                                  -hit.rotation);
    return std::abs(local.x) <= hit.rect.width / 2.0f + pad &&
           std::abs(local.y) <= hit.rect.height / 2.0f + pad;
}

std::vector<Pose> tablePoses(const ClientState& state) {
    std::vector<Pose> out;
    for (const auto& hit : handHits(state)) {
        const Vector2 c = cardCenter(hit.rect);
        out.push_back({hit.card.id(), c.x, c.y, hit.rect.width, hit.rect.height,
                       hit.rotation, false});
    }
    const auto trick = state.trick();
    for (int seat = 0; seat < 4; ++seat) {
        if (!trick[seat]) continue;
        const Slot slot = trickSlot(state.viewSlot(seat));  // rotate: me is always South
        out.push_back({trick[seat]->id(), slot.pos.x, slot.pos.y,
                       kTrickW, kTrickH, slot.rotation, false});
    }
    for (int slot : {1, 2, 3}) {  // screen slots: 1 West, 2 North, 3 East
        const int seat = state.seatAtSlot(slot);
        const bool vertical = slot != 2;
        const Vector2 origin = miniFanOrigin(slot);
        const float step = vertical ? kOppH * 0.55f : kOppW * 0.62f;
        for (int i = 0; i < state.counts()[seat] && i < 13; ++i) {
            const float x = vertical ? origin.x : origin.x + i * step;
            const float y = vertical ? origin.y + i * step : origin.y;
            out.push_back({backKey(slot, i), x, y,
                           vertical ? kOppH : kOppW, vertical ? kOppW : kOppH,
                           vertical ? 90.0f : 0.0f, true});
        }
    }
    return out;
}

float dealSeconds(const nlohmann::json& ev) {
    if (ev.value("type", std::string()) != "deal_part") return 0.0f;
    return ev.value("phase", std::string()) == "trump_pick" ? kDealFirstSeconds
                                                            : 2.0f * kDealBatchSeconds;
}

float dealLaunchOffset(bool firstDeal, int k) {
    if (firstDeal) {                               // 20 cards inside 3 s
        k = std::clamp(k, 0, 19);
        return k * ((kDealFirstSeconds - kDealFlightSeconds) / 19.0f);
    }
    k = std::clamp(k, 0, 31);                      // 2 batches of 16 cards, 2 s each
    const int batch = k / 16;
    const int withinBatch = k % 16;
    return static_cast<float>(batch) * kDealBatchSeconds +
           static_cast<float>(withinBatch) *
               ((kDealBatchSeconds - kDealFlightSeconds) / 15.0f);
}

void planAnimations(Timeline& timeline, const nlohmann::json& ev,
                    const ClientState& state, const std::vector<Pose>& before,
                    float speedScale, double maxSeconds) {
    const float cap = static_cast<float>(maxSeconds) * 0.92f;
    if (cap <= 0.01f) return;
    const float scale = std::max(0.1f, speedScale);
    const auto budget = [&](float base, float stagger = 0.0f) {
        return std::min(base * scale, std::max(0.05f, cap - stagger));
    };

    const std::string type = ev.value("type", std::string());
    const std::vector<Pose> after = tablePoses(state);

    if (type == "deal_part") {
        // The dealer hands cards out one by one, starting with the player on
        // their left. Cards that have not left yet wait, face-down, in the
        // dealer's spot. The event's hold (dealSeconds + settle) is set by the
        // app, so this plan is not squeezed into `maxSeconds`.
        const bool firstDeal = ev.value("phase", std::string()) == "trump_pick";
        const int me = state.mySeat();
        const int dealer = ((state.dealer() % 4) + 4) % 4;
        const int firstSeat = (dealer + 1) % 4;
        const Vector2 origin = dealer == me ? Vector2{kCenter.x, kVirtualHeight - kHandH}
                                            : miniFanOrigin(state.viewSlot(dealer));
        int fresh[4] = {0, 0, 0, 0};               // new cards seen so far, per seat
        for (const Pose& target : after) {
            const Pose* old = findPose(before, target.id);
            if (old) {  // already on the table: own hand re-sorts as the rest arrive
                if (std::fabs(old->x - target.x) + std::fabs(old->y - target.y) > 0.5f)
                    timeline.add({*old, target, 0.40f * scale, 0.0f, Ease::OutCubic});
                continue;
            }
            // Back keys carry the screen slot; convert to the real seat for turn order.
            const int slot = isBackKey(target.id) ? seatOfBackKey(target.id) : 0;
            if (slot < 0 || slot > 3) continue;
            const int seat = state.seatAtSlot(slot);
            const int turn = (seat - firstSeat + 4) % 4;   // 0 = dealer's left
            const int n = fresh[seat]++;
            const int k = firstDeal ? n * 4 + turn
                                    : (n / 4) * 16 + turn * 4 + n % 4;
            Pose from = target;
            from.x = origin.x;
            from.y = origin.y;
            from.rotation = isBackKey(target.id) ? target.rotation : -8.0f;
            from.faceDown = true;                  // flips face-up on arrival
            // The pile at the dealer is made of small cards (opponent size);
            // your own full-size cards grow to hand size as they fly. Only the
            // draw size changes, so no texture is rasterised per frame.
            from.scale = std::min(1.0f, kOppH / std::max(target.width, target.height));
            timeline.add({from, target, kDealFlightSeconds * scale,
                          dealLaunchOffset(firstDeal, k) * scale, Ease::OutCubic});
        }
        return;
    }

    if (type == "card_played") {
        const int seat = ev.value("seat", -1);
        const nlohmann::json cardJson = ev.value("card", nlohmann::json::object());
        const std::string id = cardJson.value("id", std::string());
        if (id.empty()) return;
        const Pose* to = findPose(after, id);
        if (!to) return;

        std::string fromId = id;
        if (seat != state.mySeat()) {
            int last = -1;
            for (int i = 0; i < 13; ++i)
                if (findPose(before, backKey(state.viewSlot(seat), i))) last = i;
            if (last < 0) return;  // hidden card count wasn't visible
            fromId = backKey(state.viewSlot(seat), last);
        }
        const Pose* from = findPose(before, fromId);
        if (!from) return;
        Pose start = *from;
        // Tween under the real card's id (an opponent's start pose is a card
        // back). The renderer replaces settled poses only when their ids match;
        // using the back id left the face-up card in its trick slot while a
        // second, flying copy landed on it.
        start.id = id;
        timeline.add({start, *to, budget(0.30f), 0.0f, Ease::OutCubic});
        return;
    }

    if (type == "trick_complete") {
        const int winner = ev.value("winner", -1);
        if (winner < 0 || winner > 3) return;
        const float sh = tableSideShift();  // not static: depends on the current screen
        const Vector2 dest[4] = {{640, 560}, {100 - sh, 624},
                                 {640, 190}, {1180 + sh, 624}};
        // Phase 8: let the four cards (and the winner's highlight) sit in their
        // slots for a beat before the sweep starts. The budget() clamp below
        // still keeps every tween inside this event's pacing window.
        float stagger = kTrickHold * scale;
        const auto trick = state.trick();
        for (int seat = 0; seat < 4; ++seat) {
            if (!trick[seat]) continue;
            const Pose* from = findPose(after, trick[seat]->id());
            if (!from) continue;
            Pose to;
            to.id = trick[seat]->id();
            to.x = dest[state.viewSlot(winner)].x + (seat - 1.5f) * 16.0f;
            to.y = dest[state.viewSlot(winner)].y;
            to.width = 38.0f;
            to.height = 54.0f;
            to.rotation = 0.0f;
            timeline.add({*from, to, budget(0.72f, stagger), stagger, Ease::InCubic});
            stagger += 0.05f * scale;
        }
    }
}

}  // namespace rl
}  // namespace nepali
