// client_rl/card_view.cpp — procedural cards + table layout for #28.
#include "card_view.hpp"

#include <algorithm>
#include <cmath>
#include <string>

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
    const Color paper = dimmed ? Fade(color::paper, 0.42f) : color::paper;
    // DrawRectanglePro pivots on rec.x/rec.y, so hand it the centre.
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

    if (card.rank == Rank::Ten) {
        const Vector2 badge = rotated(c, {rec.width * 0.26f, rec.height * 0.32f}, rotation);
        DrawCircleV(badge, rec.height * 0.11f, color::gold);
    }
}

void drawCardBack(Rectangle rec, float rotation) {
    const Vector2 c = cardCenter(rec);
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

void drawTable(Font font, const ClientState& state) {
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

    // Hidden hands as card backs (counts only — privacy invariant #25).
    auto drawMiniFan = [&](int seat, Vector2 origin, bool vertical) {
        const int count = std::max(0, state.counts()[seat]);
        const float step = vertical ? kOppH * 0.55f : kOppW * 0.62f;
        for (int i = 0; i < count && i < 13; ++i) {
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
        const std::string label = names[s.seat] + "  (T" + std::to_string(s.seat % 2) + ")";
        drawText(font, label, {s.pos.x, s.pos.y}, 17,
                 active ? color::cyan : color::gold, true);
    }

    // Trick slots: rotated four-seat table, as in the HTML.
    struct Slot { int seat; Vector2 pos; float rotation; };
    const Slot slots[4] = {{0, {640, 470}, 0.0f}, {1, {470, 350}, -90.0f},
                           {2, {640, 230}, 180.0f}, {3, {810, 350}, 90.0f}};
    const auto trick = state.trick();
    for (const auto& slot : slots) {
        Rectangle rec{slot.pos.x - kTrickW / 2, slot.pos.y - kTrickH / 2,
                      kTrickW, kTrickH};
        if (trick[slot.seat])
            drawCard(font, *trick[slot.seat], rec, slot.rotation, false, false);
        else
            drawCardBack(rec, slot.rotation);
        if (state.trickWinner() == slot.seat)
            outline({rec.x - 8, rec.y - 8, rec.width + 16, rec.height + 16},
                    slot.rotation, 3, color::cyan);
    }

    // Our fan — drawn last so it overlaps the table.
    for (const auto& hit : handHits(state))
        drawCard(font, hit.card, hit.rect, hit.rotation, !hit.playable, hit.hinted);
}

}  // namespace rl
}  // namespace nepali
