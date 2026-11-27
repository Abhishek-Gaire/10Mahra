// client_rl/card_view.cpp — procedural cards + table layout for #28.
#include "card_view.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "card_atlas.hpp"
#include "i18n.hpp"
#include "text_atlas.hpp"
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

const std::string& label(const ClientState& state, const char* key) {
    return tr(state.settings().language, key);
}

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

// The four trick slots, shared by drawTable(), tablePoses() and planning.
struct Slot { int seat; Vector2 pos; float rotation; };
Slot trickSlot(int seat) {
    static const Slot slots[4] = {{0, {640, 470}, 0.0f}, {1, {470, 350}, -90.0f},
                                  {2, {640, 230}, 180.0f}, {3, {810, 350}, 90.0f}};
    return slots[seat >= 0 && seat < 4 ? seat : 0];
}

Vector2 miniFanOrigin(int seat) {
    if (seat == 2) return {kCenter.x - 130, 92};
    if (seat == 1) return {70, kCenter.y - 60};
    return {kVirtualWidth - 70 - kOppH, kCenter.y - 60};  // seat 3
}

bool isBackKey(const std::string& id) {
    return id.rfind("back:", 0) == 0;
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

void heart(Vector2 c, float s, Color tint, float rot) {
    DrawCircleV(rotated(c, {-s * 0.20f, -s * 0.16f}, rot), s * 0.245f, tint);
    DrawCircleV(rotated(c, {s * 0.20f, -s * 0.16f}, rot), s * 0.245f, tint);
    DrawTriangle(rotated(c, {-s * 0.43f, -s * 0.04f}, rot),
                 rotated(c, {s * 0.43f, -s * 0.04f}, rot),
                 rotated(c, {0, s * 0.55f}, rot), tint);
}

}  // namespace

void drawSuit(Vector2 center, float size, Suit suit, Color tint, float rotation) {
    switch (suit) {
        case Suit::Hearts:
            heart(center, size, tint, rotation);
            break;
        case Suit::Diamonds:
            DrawPoly(center, 4, size * 0.52f, 45.0f + rotation, tint);
            break;
        case Suit::Spades:
            heart(center, size, tint, rotation + 180.0f);
            DrawTriangle(rotated(center, {-size * 0.16f, size * 0.28f}, rotation),
                         rotated(center, {size * 0.16f, size * 0.28f}, rotation),
                         rotated(center, {0, size * 0.52f}, rotation), tint);
            break;
        case Suit::Clubs:
            DrawCircleV(rotated(center, {0, -size * 0.27f}, rotation), size * 0.27f, tint);
            DrawCircleV(rotated(center, {-size * 0.27f, size * 0.13f}, rotation), size * 0.27f, tint);
            DrawCircleV(rotated(center, {size * 0.27f, size * 0.13f}, rotation), size * 0.27f, tint);
            DrawTriangle(rotated(center, {-size * 0.13f, size * 0.22f}, rotation),
                         rotated(center, {size * 0.13f, size * 0.22f}, rotation),
                         rotated(center, {0, size * 0.52f}, rotation), tint);
            break;
    }
}

void drawCard(Font font, const Card& card, Rectangle rec, float rotation,
              bool dimmed, bool hinted) {
    const Vector2 c = cardCenter(rec);
    if (hinted) {
        DrawRectanglePro({c.x, c.y, rec.width + 14, rec.height + 14},
                         {rec.width / 2 + 7, rec.height / 2 + 7}, rotation, color::cyan);
    }
    const Texture2D art = cardAtlas().loaded() ? cardAtlas().face(card) : Texture2D{};
    if (art.id != 0) {
        // DrawTexturePro pivots on rec.x/rec.y, so hand it the centre, just
        // like the old DrawRectanglePro call did.
        DrawTexturePro(art, {0, 0, static_cast<float>(art.width),
                             static_cast<float>(art.height)},
                       {c.x, c.y, rec.width, rec.height},
                       {rec.width / 2, rec.height / 2}, rotation,
                       dimmed ? Fade(WHITE, 0.45f) : WHITE);
    } else {
        const Color paper = dimmed ? Fade(color::paper, 0.42f) : color::paper;
        DrawRectanglePro({c.x, c.y, rec.width, rec.height},
                         {rec.width / 2, rec.height / 2}, rotation, paper);
        outline(rec, rotation, 2, Fade(color::ink, dimmed ? 0.3f : 0.75f));

        const Color tint = dimmed ? Fade(suitColor(card.suit), 0.45f) : suitColor(card.suit);
        const std::string rank = card.rankString();
        const Vector2 rp = rotated(c, {-rec.width * 0.31f, -rec.height * 0.33f}, rotation);
        const float fontSize = rec.height * 0.24f;
        const float tw = MeasureTextEx(font, rank.c_str(), fontSize, 1).x;
        DrawTextPro(font, rank.c_str(), rp, {tw / 2.0f, fontSize / 2.0f},
                    rotation, fontSize, 1, tint);
        drawSuit(rotated(c, {-rec.width * 0.30f, -rec.height * 0.15f}, rotation),
                 rec.height * 0.13f, card.suit, tint, rotation);
        drawSuit(c, rec.height * 0.40f, card.suit, tint, rotation);
    }

    // #2: a soft red cross makes an unplayable card obvious even at a glance.
    if (dimmed) {
        const Vector2 tl = rotated(c, {-rec.width * 0.40f, -rec.height * 0.42f}, rotation);
        const Vector2 br = rotated(c, {rec.width * 0.40f, rec.height * 0.42f}, rotation);
        const Vector2 tr = rotated(c, {rec.width * 0.40f, -rec.height * 0.42f}, rotation);
        const Vector2 bl = rotated(c, {-rec.width * 0.40f, rec.height * 0.42f}, rotation);
        const Color cross = Fade(color::red, 0.55f);
        DrawLineEx(tl, br, 2.5f, cross);
        DrawLineEx(tr, bl, 2.5f, cross);
    }

    if (card.rank == Rank::Ten) {
        const Vector2 badge = rotated(c, {rec.width * 0.26f, rec.height * 0.32f}, rotation);
        DrawCircleV(badge, rec.height * 0.11f, color::gold);
    }
}

void drawCardBack(Rectangle rec, float rotation) {
    const Vector2 c = cardCenter(rec);
    if (cardAtlas().loaded() && cardAtlas().back().id != 0) {
        const Texture2D& art = cardAtlas().back();
        DrawTexturePro(art, {0, 0, static_cast<float>(art.width),
                             static_cast<float>(art.height)},
                       {c.x, c.y, rec.width, rec.height},
                       {rec.width / 2, rec.height / 2}, rotation, WHITE);
        return;
    }
    DrawRectanglePro({c.x, c.y, rec.width, rec.height},
                     {rec.width / 2, rec.height / 2}, rotation, color::panelLight);
    outline(rec, rotation, 2, color::gold);
    for (int i = -1; i <= 1; ++i) {
        const Vector2 p = rotated(c, {i * rec.width * 0.22f, 0}, rotation);
        DrawPoly(p, 4, rec.height * 0.16f, 45.0f + rotation,
                 Fade(color::gold, 0.55f));
    }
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
    for (int i = 0; i < n; ++i) {
        const float t = (n > 1) ? (2.0f * i) / (n - 1) - 1.0f : 0.0f;
        const float angle = t * 8.0f;
        const float lift = 26.0f * (t * t - 1.0f);
        CardHit hit;
        hit.card = hand[i];
        hit.rect = {kCenter.x - total / 2.0f + i * spacing,
                    kVirtualHeight - kHandH - 18.0f + lift, kHandW, kHandH};
        hit.rotation = angle;
        hit.playable = isPlayable(hand[i]);
        hit.hinted = !state.hintId().empty() && state.hintId() == hand[i].id();
        out.push_back(hit);
    }
    return out;
}

float turnPulse() { return pulseValue(GetTime()); }

void drawCardFocus(const CardHit& hit, Color tint) {
    outline({hit.rect.x - 6, hit.rect.y - 6, hit.rect.width + 12, hit.rect.height + 12},
            hit.rotation, 3, tint);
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
        const Slot slot = trickSlot(seat);
        out.push_back({trick[seat]->id(), slot.pos.x, slot.pos.y,
                       kTrickW, kTrickH, slot.rotation, false});
    }
    for (int seat : {1, 2, 3}) {
        const bool vertical = seat != 2;
        const Vector2 origin = miniFanOrigin(seat);
        const float step = vertical ? kOppH * 0.55f : kOppW * 0.62f;
        for (int i = 0; i < state.counts()[seat] && i < 13; ++i) {
            const float x = vertical ? origin.x : origin.x + i * step;
            const float y = vertical ? origin.y + i * step : origin.y;
            out.push_back({backKey(seat, i), x, y,
                           vertical ? kOppH : kOppW, vertical ? kOppW : kOppH,
                           vertical ? 90.0f : 0.0f, true});
        }
    }
    return out;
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
        float stagger = 0.0f;
        for (const Pose& target : after) {
            const Pose* old = findPose(before, target.id);
            Pose from = old ? *old : target;
            if (!old) {
                // New cards fly in from the deck and flip face-up on arrival.
                from.x = kCenter.x;
                from.y = kCenter.y - 20.0f;
                from.rotation = isBackKey(target.id) ? 0.0f : -8.0f;
                from.faceDown = true;
            }
            timeline.add({from, target, budget(0.28f, stagger), stagger, Ease::OutCubic});
            if (!old) stagger += 0.008f * scale;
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
                if (findPose(before, backKey(seat, i))) last = i;
            if (last < 0) return;  // hidden card count wasn't visible
            fromId = backKey(seat, last);
        }
        const Pose* from = findPose(before, fromId);
        if (!from) return;
        timeline.add({*from, *to, budget(0.30f), 0.0f, Ease::OutCubic});
        return;
    }

    if (type == "trick_complete") {
        const int winner = ev.value("winner", -1);
        if (winner < 0 || winner > 3) return;
        static const Vector2 dest[4] = {{640, 560}, {100, 624},
                                        {640, 190}, {1180, 624}};
        float stagger = 0.0f;
        const auto trick = state.trick();
        for (int seat = 0; seat < 4; ++seat) {
            if (!trick[seat]) continue;
            const Pose* from = findPose(after, trick[seat]->id());
            if (!from) continue;
            Pose to;
            to.id = trick[seat]->id();
            to.x = dest[winner].x + (seat - 1.5f) * 16.0f;
            to.y = dest[winner].y;
            to.width = 38.0f;
            to.height = 54.0f;
            to.rotation = 0.0f;
            timeline.add({*from, to, budget(0.72f, stagger), stagger, Ease::InCubic});
            stagger += 0.05f * scale;
        }
    }
}

void drawAnimated(Font font, const Timeline& timeline) {
    for (const Pose& pose : timeline.poses()) {
        const Rectangle rec{pose.x - pose.width / 2.0f, pose.y - pose.height / 2.0f,
                            pose.width, pose.height};
        if (pose.faceDown) {
            drawCardBack(rec, pose.rotation);
        } else {
            const Card card = Card::fromId(pose.id);
            if (card.valid()) drawCard(font, card, rec, pose.rotation, false, false);
        }
    }
}

void drawTable(Font font, const ClientState& state, const Timeline& timeline) {
    ClearBackground(color::felt);
    DrawEllipse(kCenter.x, kCenter.y, 470, 210, color::feltDark);
    DrawEllipseLines(kCenter.x, kCenter.y, 470, 210, Fade(color::gold, 0.25f));

    // Scoreboard (the HTML `renderScoreboard()`).
    DrawRectangleRounded({20, 18, 320, 118}, 0.04f, 8, color::panel);
    const auto names = state.settings().playerNames;
    const std::string dealer = names[state.dealer()];
    drawText(font, label(state, "round") + " " + std::to_string(state.round()),
             {36, 30}, 20, color::gold);
    drawText(font,
             label(state, "tens") + "  " + std::to_string(state.tens()[0]) + " : " +
             std::to_string(state.tens()[1]), {36, 60}, 18, color::paper);
    std::string match = label(state, "match") + " " +
                        std::to_string(state.matchWins()[0]) + " : " +
                        std::to_string(state.matchWins()[1]);
    if (state.matchTarget() > 0)
        match += "  (" + label(state, "firstTo") + " " +
                 std::to_string(state.matchTarget()) + ")";
    drawText(font, match, {36, 88}, 17, color::muted);
    drawText(font, label(state, "dealer") + ": " + dealer, {36, 110}, 15, color::muted);

    // Trump badge.
    DrawRectangleRounded({560, 18, 160, 74}, 0.08f, 8, color::panel);
    drawText(font, label(state, "trump"), {640, 28}, 16, color::muted);
    if (state.trump())
        drawSuit({640, 66}, 30, *state.trump(), color::gold, 0);
    else
        drawText(font, "?", {632, 48}, 26, color::gold);

    // Connection badge.
    drawText(font, label(state, state.connected() ? "online" : "offline"),
             {1120, 28}, 16, state.connected() ? color::green : color::muted);

    // #3: small review panel for the trick that just left the table.
    const auto last = state.lastTrick();
    if (std::any_of(last.begin(), last.end(), [](const auto& c) { return c.has_value(); })) {
        DrawRectangleRounded({910, 130, 320, 150}, 0.05f, 8, color::panel);
        drawText(font, label(state, "lastTrick"), {1070, 150}, 16, color::gold, true);
        for (int seat = 0; seat < 4; ++seat) {
            const Rectangle rec{934.0f + seat * 76.0f, 180.0f, 52.0f, 76.0f};
            if (last[seat])
                drawCard(font, *last[seat], rec, 0.0f, false, false);
            else
                drawCardBack(rec, 0.0f);
            if (state.lastTrickWinner() == seat)
                outline({rec.x - 4, rec.y - 4, rec.width + 8, rec.height + 8},
                        0.0f, 2, color::cyan);
        }
    }

    // Hidden hands as card backs (counts only — privacy invariant #25).
    auto drawMiniFan = [&](int seat, Vector2 origin, bool vertical) {
        const int count = std::max(0, state.counts()[seat]);
        const float step = vertical ? kOppH * 0.55f : kOppW * 0.62f;
        for (int i = 0; i < count && i < 13; ++i) {
            if (timeline.active(backKey(seat, i))) continue;
            const Rectangle rec = vertical
                ? Rectangle{origin.x, origin.y + i * step, kOppH, kOppW}
                : Rectangle{origin.x + i * step, origin.y, kOppW, kOppH};
            drawCardBack(rec, vertical ? 90.0f : 0.0f);
        }
    };
    drawMiniFan(2, {kCenter.x - 130, 92}, false);
    drawMiniFan(1, {70, kCenter.y - 60}, true);
    drawMiniFan(3, {kVirtualWidth - 70 - kOppH, kCenter.y - 60}, true);

    // Seat labels + team chips.
    struct SeatUi { int seat; Vector2 pos; };
    const SeatUi seats[4] = {{0, {640, 566}}, {1, {60, 640}},
                             {2, {640, 150}}, {3, {1160, 640}}};
    for (const auto& s : seats) {
        const bool active = state.phase() == Phase::Playing && state.turn() == s.seat;
        if (active) {
            // #1: pulsing ring + tint around whoever is on turn. Hidden hands
            // stay hidden — this only marks the seat, never a card (#25).
            const float p = turnPulse();
            const float w = 240.0f;
            const float h = 42.0f;
            const Rectangle rec{std::clamp(s.pos.x - w / 2.0f, 8.0f,
                                           kVirtualWidth - w - 8.0f),
                                s.pos.y - h / 2.0f, w, h};
            DrawRectangleRounded(rec, 0.16f, 8, Fade(color::cyan, 0.06f + 0.14f * p));
            DrawRectangleRoundedLinesEx(rec, 0.16f, 8, 1.0f + 2.0f * p,
                                        Fade(color::cyan, 0.35f + 0.55f * p));
        }
        const std::string label = names[s.seat] + "  (T" + std::to_string(s.seat % 2) + ")";
        drawText(font, label, {s.pos.x, s.pos.y}, 17,
                 active ? color::cyan : color::gold, true);
    }

    // Trick slots: rotated four-seat table, as in the HTML. A card with a
    // running tween is drawn by drawAnimated() instead.
    const auto trick = state.trick();
    for (int seat = 0; seat < 4; ++seat) {
        const Slot slot = trickSlot(seat);
        Rectangle rec{slot.pos.x - kTrickW / 2, slot.pos.y - kTrickH / 2,
                      kTrickW, kTrickH};
        if (trick[seat] && timeline.active(trick[seat]->id())) continue;
        if (trick[seat])
            drawCard(font, *trick[seat], rec, slot.rotation, false, false);
        else
            drawCardBack(rec, slot.rotation);
        if (state.trickWinner() == seat)
            outline({rec.x - 8, rec.y - 8, rec.width + 16, rec.height + 16},
                    slot.rotation, 3, color::cyan);
    }

    // #2: when part of the fan is crossed out, say which suit is required.
    if (state.phase() == Phase::Playing && state.turn() == state.mySeat() &&
        state.ledSuit() && state.playableCards().size() < state.hand().size()) {
        const std::string follow = label(state, "mustFollow");
        const float size = 16.0f;
        drawText(font, follow, {640, 548}, size, Fade(color::gold, 0.9f), true);
        drawSuit({640 + textWidth(font, follow, size) / 2.0f + 14.0f, 548},
                 16, *state.ledSuit(), suitColor(*state.ledSuit()), 0.0f);
    }

    // A softer pulse under our own fan makes the turn obvious even when the
    // seat label is off to the side (#1).
    if (state.phase() == Phase::Playing && state.turn() == state.mySeat()) {
        const float p = turnPulse();
        DrawEllipse(kCenter.x, kVirtualHeight - 34, 430, 34,
                    Fade(color::cyan, 0.03f + 0.09f * p));
        DrawEllipseLines(kCenter.x, kVirtualHeight - 34, 430, 34,
                         Fade(color::cyan, 0.10f + 0.22f * p));
    }

    // Our fan — drawn last so it overlaps the table.
    for (const auto& hit : handHits(state)) {
        if (timeline.active(hit.card.id())) continue;
        drawCard(font, hit.card, hit.rect, hit.rotation, !hit.playable, hit.hinted);
    }
}

}  // namespace rl
}  // namespace nepali
