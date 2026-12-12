// client_rl/px_hits.cpp — see px_hits.hpp.
#include "px_hits.hpp"

#include <algorithm>

#include "i18n.hpp"
#include "name_rules.hpp"

namespace nepali {
namespace rl {
namespace {

void appendCodepoint(std::string& s, int cp) {
    if (cp < 0x80) {
        s.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// dir = +1 steps forward, -1 steps back (wrapping).
std::string nextValue(const std::string& current, const char* const* values, int n, int dir = 1) {
    for (int i = 0; i < n; ++i)
        if (current == values[i]) return values[(i + dir + n) % n];
    return values[0];
}

void sendRules(PxHitContext& ctx, const PxSend& send, Rules rules) {
    send({{"type", "set_rules"}, {"rules", rules.toJson()}});
}

// #8: mirror the browser's UI-sound map — back/cancel, settings toggles, click
// for everything else. Sliders are handled in App (they commit on release).
const char* uiSoundFor(const std::string& id) {
    if (id == "btn-lobby-back" || id == "btn-join-back" || id == "btn-back" || id == "btn-stats-back" ||
        id == "btn-howto-back" || id == "btn-multi-back" || id == "btn-leave-no" || id == "btn-log-close" || id == "btn-reset-no" ||
        id == "btn-resume-cancel" || id == "btn-tut-back" || id == "btn-tut-skip")
        return "sfx/ui_back.wav";
    if (id == "speed" || id == "dealer" || id == "rotation" || id == "tie" ||
        id == "difficulty" || id == "match" || id == "memory" ||
        id == "must-hold" || id == "require-face")
        return "sfx/ui_toggle.wav";
    return "sfx/ui_click.wav";
}

void uiFeedback(PxHitContext& ctx, const std::string& id) {
    if (ctx.uiSound) ctx.uiSound(uiSoundFor(id));
}

}  // namespace

bool dispatchPxHit(const px::HitRect& hit, PxHitContext& ctx, const PxSend& send) {
    if (!hit.enabled) return false;
    // Steppers register a "<id>-prev" zone: same action as "<id>", one step back.
    std::string id = hit.id;
    int dir = 1, seg = -1;
    if (id.size() > 5 && id.compare(id.size() - 5, 5, "-prev") == 0) {
        id.resize(id.size() - 5);
        dir = -1;
    } else {
        // Segmented selectors add "<id>-<n>" hit zones so a tap can pick a value
        // directly. Normalise it back to the base id here; `seg` selects it.
        static const char* const kSegmented[] = {"speed", "dealer", "difficulty"};
        for (const char* base : kSegmented) {
            const std::string prefix = std::string(base) + "-";
            if (id.rfind(prefix, 0) != 0) continue;
            const std::string tail = id.substr(prefix.size());
            if (tail.size() == 1 && tail[0] >= '0' && tail[0] <= '9') {
                seg = tail[0] - '0';
                id = base;
            }
            break;
        }
    }

    if (id == "btn-play") {
        // Single Player starts immediately. With an unfinished saved game,
        // ask first: Continue previous game or New game.
        if (ctx.resumeOpen && ctx.state.resumeAvailable())
            *ctx.resumeOpen = true;
        else if (ctx.tutorial && !ctx.tutorial->seen && ctx.state.stats().rounds == 0)
            *ctx.tutorial = TutorialState{true, 0, true, false};  // first time ever: teach, then deal
        else
            send({{"type", "start_game"}});
    } else if (id == "btn-howto-tutorial") {
        if (ctx.tutorial) *ctx.tutorial = TutorialState{true, 0, false, ctx.tutorial->seen};
    } else if (id == "btn-tut-back") {
        if (ctx.tutorial && ctx.tutorial->step > 0) --ctx.tutorial->step;
    } else if (id == "btn-tut-next" || id == "btn-tut-skip") {
        if (ctx.tutorial) {
            if (id == "btn-tut-next" && ctx.tutorial->step + 1 < px::kTutorialSteps) {
                ++ctx.tutorial->step;
            } else {
                // Finished or skipped: never auto-open again; deal if PLAY opened it.
                const bool start = ctx.tutorial->startsGame;
                *ctx.tutorial = TutorialState{false, 0, false, true};
                if (start) send({{"type", "start_game"}});
            }
        }
    } else if (id == "btn-resume-continue") {
        if (ctx.resumeOpen) *ctx.resumeOpen = false;
        send({{"type", "resume_game"}});
    } else if (id == "btn-resume-new") {
        if (ctx.resumeOpen) *ctx.resumeOpen = false;
        send({{"type", "start_game"}});
    } else if (id == "btn-resume-cancel") {
        if (ctx.resumeOpen) *ctx.resumeOpen = false;
    } else if (id == "btn-multi") {
        if (ctx.multiOpen) *ctx.multiOpen = true;
    } else if (id == "btn-multi-back") {
        if (ctx.multiOpen) *ctx.multiOpen = false;
    } else if (id == "btn-mp-lobby") {
        send({{"type", "goto_scene"}, {"scene", "lobby"}});
    } else if (id == "btn-lobby-back") {
        send({{"type", "goto_scene"}, {"scene", "home"}});
    } else if (id == "btn-start") {
        send({{"type", "start_game"}});
    } else if (id.rfind("seat-", 0) == 0) {
        // #23: taking an empty seat is a host command; it never picks cards.
        if (hit.index >= 0 && hit.index < 4)
            send(ClientState::takeSeat(hit.index));
    } else if (id == "btn-settings" || id == "btn-stats" || id == "btn-howto" ||
               id == "btn-host") {
        const char* scene = id == "btn-settings" ? "settings"
                          : id == "btn-stats"   ? "stats"
                          : id == "btn-host"    ? "host"
                                                : "howto";
        send({{"type", "goto_scene"}, {"scene", scene}});
    } else if (id == "btn-back" || id == "btn-stats-back" || id == "btn-howto-back") {
        send({{"type", "goto_scene"}, {"scene", "home"}});
    } else if (id.rfind("match-", 0) == 0) {
        Rules rules = ctx.state.settings().rules;
        rules.matchTarget = hit.index;
        sendRules(ctx, send, rules);
    } else if (id == "speed") {
        static const char* const values[] = {"Slow", "Normal", "Fast"};
        send({{"type", "set_setting"},
              {"key", "speed"},
              {"value", seg >= 0 && seg < 3
                            ? values[seg]
                            : nextValue(ctx.state.settings().speed, values, 3, dir)}});
    } else if (id == "lang-en" || id == "lang-ne") {
        send({{"type", "set_setting"},
              {"key", "language"},
              {"value", id == "lang-en" ? "English" : "Nepali"}});
    } else if (id.rfind("name-", 0) == 0) {
        int idx = hit.index;
        if (idx < 0 && id.size() == 6 && id[5] >= '0' && id[5] <= '3')
            idx = id[5] - '0';
        ctx.focusName = idx;
    } else if (id == "dealer" || id == "rotation" || id == "tie" ||
               id == "difficulty" || id == "match" || id == "memory") {
        Rules rules = ctx.state.settings().rules;
        if (id == "dealer") rules.startingDealer = seg >= 0 && seg < 4
            ? seg : (rules.startingDealer + dir + 4) % 4;
        if (id == "rotation") rules.rotation = static_cast<DealerRotation>(
            (static_cast<int>(rules.rotation) + dir + 4) % 4);
        if (id == "tie") rules.tie = static_cast<TieRule>((static_cast<int>(rules.tie) + dir + 2) % 2);
        if (id == "difficulty") rules.aiDifficulty = static_cast<AiDifficulty>(
            seg >= 0 && seg < 3 ? seg : (static_cast<int>(rules.aiDifficulty) + dir + 3) % 3);
        if (id == "match") {
            static const int targets[] = {4, 8, 12, 0};
            int index = 0;
            for (int i = 0; i < 4; ++i) if (targets[i] == rules.matchTarget) index = i;
            rules.matchTarget = targets[(index + dir + 4) % 4];
        }
        if (id == "memory") {
            static const int windows[] = {5, 8, 13};
            int index = 2;
            for (int i = 0; i < 3; ++i) if (windows[i] == rules.aiMemoryTricks) index = i;
            rules.aiMemoryTricks = windows[(index + dir + 3) % 3];
        }
        sendRules(ctx, send, rules);
    } else if (id == "must-hold") {
        Rules rules = ctx.state.settings().rules;
        rules.mustHoldTrumpSuit = !rules.mustHoldTrumpSuit;
        sendRules(ctx, send, rules);
    } else if (id == "require-face") {
        Rules rules = ctx.state.settings().rules;
        rules.requireFaceCard = !rules.requireFaceCard;
        sendRules(ctx, send, rules);
    } else if (id == "btn-reset") {
        if (ctx.confirmReset) *ctx.confirmReset = true;   // ask first
        else send({{"type", "reset_settings"}});
    } else if (id == "btn-reset-yes") {
        if (ctx.confirmReset) *ctx.confirmReset = false;
        send({{"type", "reset_settings"}});
    } else if (id == "btn-reset-no") {
        if (ctx.confirmReset) *ctx.confirmReset = false;
    } else if (id == "btn-reset-stats") {
        send({{"type", "reset_stats"}});
    } else if (id == "btn-hint") {
        if (ctx.canAct) {
            ctx.state.dismissModals();
            send({{"type", "hint"}});
        } else if (ctx.toast) {
            ctx.toast(tr(ctx.state.settings().language, "notTurn"));
        }
    } else if (id == "btn-leave") {
        ctx.confirmLeave = true;
    } else if (id == "btn-log") {
        // #19: the log is a local view; the host never hears about it.
        ctx.logOpen = !ctx.logOpen;
    } else if (id == "btn-log-close") {
        ctx.logOpen = false;
    } else if (id == "trump-btn") {
        static const char suits[] = {'S', 'H', 'D', 'C'};
        Suit suit;
        if (hit.index >= 0 && hit.index < 4 &&
            nepali::suitFromChar(suits[hit.index], suit))
            send(ClientState::pickTrump(suit));
    } else if (id == "btn-leave-yes") {
        ctx.confirmLeave = false;
        ctx.leaving = true;
        send({{"type", "confirm_leave"}});
    } else if (id == "btn-leave-no") {
        ctx.confirmLeave = false;
    } else if (id == "btn-again") {
        ctx.state.dismissModals();
        ctx.confirmLeave = false;
        send({{"type", "next_round"}});
    } else if (id == "btn-home" || id == "btn-match-home") {
        ctx.leaving = true;
        ctx.state.dismissModals();
        ctx.confirmLeave = false;
        send({{"type", "goto_scene"}, {"scene", "home"}});
    } else if (id == "btn-newmatch") {
        ctx.leaving = true;
        ctx.state.dismissModals();
        ctx.confirmLeave = false;
        send({{"type", "start_game"}});
    } else {
        return false;  // "card" hits are handled with rotation-aware handHits()
    }
    // #8: a hint outside your turn is rejected without the browser's blip.
    if (id != "btn-hint" || ctx.canAct) uiFeedback(ctx, id);
    return true;
}

bool handlePxHit(const px::HitRect& hit, PxHitContext& ctx, const PxSend& send) {
    if (!hit.enabled) return false;
    const std::string& id = hit.id;
    const Pointer& p = ctx.pointer;
    const bool over = CheckCollisionPointRec(p.pos, hit.r);

    // Sliders capture the drag on press and follow the pointer's x until release,
    // even when the pointer wanders off the thin 20px track (a slider should not
    // stop sliding just because the drag drifts a few pixels vertically).
    if (id == "music" || id == "sfx") {
        std::optional<float>& value = id == "music" ? ctx.music : ctx.sfx;
        if (p.pressed && over) ctx.sliderDrag = id;
        if (p.down && ctx.sliderDrag == id)
            value = clamp01((p.pos.x - hit.r.x) / hit.r.width);
        if (p.released && ctx.sliderDrag == id) {
            value = clamp01((p.pos.x - hit.r.x) / hit.r.width);  // commit where released
            send({{"type", "set_setting"}, {"key", id}, {"value", *value}});
            if (ctx.uiSound) ctx.uiSound("sfx/ui_toggle.wav");
            value.reset();
            ctx.sliderDrag.clear();
        }
        return true;
    }
    if (!p.pressed || !over) return false;
    return dispatchPxHit(hit, ctx, send);
}

bool activatePxHit(const px::HitRect& hit, PxHitContext& ctx, const PxSend& send) {
    return hit.enabled && dispatchPxHit(hit, ctx, send);
}

void handlePxNameInput(PxHitContext& ctx, const PxSend& send) {
    if (ctx.focusName < 0 || ctx.focusName >= 4) return;
    std::string& value = ctx.names[static_cast<std::size_t>(ctx.focusName)];
    bool changed = false;
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
        ctx.focusName = -1;
        return;
    }
    if (IsKeyPressed(KEY_BACKSPACE) && !value.empty()) {
        value.pop_back();
        changed = true;
    }
    int cp = 0;
    while ((cp = nextTypedChar()) != 0) {
        if (cp == '\b') {
            if (!value.empty()) { value.pop_back(); changed = true; }
            continue;
        }
        if (cp == '\n' || cp == '\r') {
            ctx.focusName = -1;
            break;
        }
        // #38: letters, digits and spaces only (no leading space); anything else, e.g.
        // Devanagari from a phone keyboard, is ignored instead of rendering unshaped.
        if (!isPlayerNameChar(cp) || (cp == ' ' && value.empty())) continue;
        if (value.size() < kMaxPlayerNameLength) {
            appendCodepoint(value, cp);
            changed = true;
        }
    }
    if (changed)
        send({{"type", "set_player_name"}, {"seat", ctx.focusName}, {"name", value}});
}

}  // namespace rl
}  // namespace nepali
