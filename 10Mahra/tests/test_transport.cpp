// tests/test_transport.cpp — #36: transport seam, host routing and privacy.
// Links nepali_net (not core alone) because it exercises GameRoom.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "bluetooth_relay_transport.hpp"
#include "discovery.hpp"
#include "embedded_sounds.hpp"
#include "game_room.hpp"
#include "loopback_transport.hpp"
#include "net_link.hpp"
#include "net_util.hpp"
#include "settings_store.hpp"
#include "stats_store.hpp"
#include "transport.hpp"

using namespace nepali;

namespace {

const nlohmann::json* findFor(const std::vector<LoopbackTransport::Sent>& sent,
                             PeerId peer, const std::string& type) {
    for (const auto& s : sent)
        if (s.peer == peer && s.msg.value("type", "") == type) return &s.msg;
    return nullptr;
}

const nlohmann::json* findSeatDeal(const std::vector<LoopbackTransport::Sent>& sent,
                                   PeerId peer, int seat) {
    for (const auto& s : sent)
        if (s.peer == peer && s.msg.value("type", "") == "deal_part" &&
            s.msg.value("seat", -1) == seat) return &s.msg;
    return nullptr;
}

// Keeps snapshot tests from leaving files behind, even when a REQUIRE throws.
struct TempFile {
    explicit TempFile(std::string p) : path(std::move(p)) {
        std::remove(path.c_str());
    }
    ~TempFile() {
        std::remove(path.c_str());
        std::remove((path + ".tmp").c_str());
    }
    std::string path;
};

char suitLetter(const std::string& glyph) {
    if (glyph == "\xE2\x99\xA0") return 'S';
    if (glyph == "\xE2\x99\xA5") return 'H';
    if (glyph == "\xE2\x99\xA6") return 'D';
    return 'C';
}

// A face-card redeal can send the picker back to TrumpSelection. Pick from
// the newest deal until play starts; drop superseded events so callers still
// see exactly one 13-card deal.
void pickUntilPlaying(GameRoom& room, LoopbackTransport& net, PeerId peer) {
    for (int attempt = 0; attempt < 25 &&
         room.session().phase() == Phase::TrumpSelection; ++attempt) {
        const auto sent = net.sent();
        const nlohmann::json* deal = nullptr;
        for (auto it = sent.rbegin(); it != sent.rend(); ++it)
            if (it->peer == peer && it->msg.value("type", "") == "deal_part" &&
                it->msg.value("phase", "") == "trump_pick") {
                deal = &it->msg;
                break;
            }
        if (!deal) return;   // the caller's REQUIRE reports the missing deal
        const std::string glyph = (*deal)["you"][0]["suit"].get<std::string>();
        net.clearSent();     // leave only the events from this final pick
        room.enqueueMessage(peer, nlohmann::json{{"type", "pick_trump"},
                                                 {"suit", std::string(1, suitLetter(glyph))}});
        room.pump();
    }
}

}  // namespace

TEST_CASE("framed JSON codec handles split and multiple messages") {
    std::string buf = encodeFrame("{\"type\":\"one\"}") +
                      encodeFrame("{\"type\":\"two\"}");
    buf += "\x00\x00";  // start of a third frame

    std::vector<std::string> frames;
    CHECK(decodeFrames(buf, frames) == FrameStatus::Ok);
    REQUIRE(frames.size() == 2);
    CHECK(frames[0] == "{\"type\":\"one\"}");
    CHECK(frames[1] == "{\"type\":\"two\"}");
    CHECK(decodeFrames(buf, frames) == FrameStatus::NeedMore);

    std::string bad = "\xFF\xFF\xFF\xFF";
    CHECK(decodeFrames(bad, frames) == FrameStatus::Error);
}

TEST_CASE("masked WebSocket frames over 127 bytes decode (signed-char trap)") {
    const std::string plain(200, 'x');
    std::string payload = plain;
    const unsigned char mask[4] = {0x11, 0x22, 0x33, 0x44};
    for (std::size_t i = 0; i < payload.size(); ++i)
        payload[i] = static_cast<char>(static_cast<unsigned char>(payload[i]) ^ mask[i % 4]);

    std::string frame;
    frame.push_back(static_cast<char>(0x81));          // FIN + text
    frame.push_back(static_cast<char>(0x80 | 126));    // masked, 16-bit length
    frame.push_back(static_cast<char>(0));             // length high byte
    frame.push_back(static_cast<char>(200));           // >= 128: negative as char
    frame.append(reinterpret_cast<const char*>(mask), 4);
    frame += payload;

    WsFrame decoded;
    REQUIRE(decodeWsFrame(frame, decoded) == WsFrameStatus::Ok);
    CHECK(decoded.opcode == 0x1);
    CHECK(decoded.payload == plain);
    CHECK(frame.empty());

    // The server's own frames use the same extended-length path.
    std::string out;
    appendWsTextFrame(out, plain);
    CHECK(out.size() == 2 + 2 + plain.size());
    CHECK(out.substr(0, 4) == std::string("\x81\x7E\x00\xC8", 4));
}

TEST_CASE("loopback transport reports lifecycle and records outbound messages") {
    LoopbackTransport net;
    std::vector<TransportEventKind> seen;
    net.setHandler([&](const TransportEvent& e) { seen.push_back(e.kind); });

    PeerId a = net.connect();
    PeerId b = net.connect();
    REQUIRE(seen.size() == 2);
    CHECK(seen[0] == TransportEventKind::Connected);
    CHECK(net.send(a, {{"type", "private"}}));
    net.broadcast({{"type", "public"}});

    auto sent = net.sent();
    CHECK(std::count_if(sent.begin(), sent.end(), [&](const auto& s) {
              return s.peer == a && s.msg.value("type", "") == "private";
          }) == 1);
    CHECK(std::count_if(sent.begin(), sent.end(), [&](const auto& s) {
              return s.peer == b && s.msg.value("type", "") == "public";
          }) == 1);

    net.disconnect(a);
    CHECK(seen.back() == TransportEventKind::Disconnected);
}

TEST_CASE("GameRoom sends welcome and private deals to the right peer only") {
    LoopbackTransport net;
    GameRoom room(net, "", "");   // no snapshot file in tests

    PeerId south = net.connect();
    PeerId west = net.connect();
    room.pump();

    auto sent = net.sent();
    const auto* wsouth = findFor(sent, south, "welcome");
    const auto* wwest = findFor(sent, west, "welcome");
    REQUIRE(wsouth != nullptr);
    REQUIRE(wwest != nullptr);
    CHECK((*wsouth)["seat"] == 0);
    CHECK((*wwest)["seat"] == 1);

    net.clearSent();
    room.enqueueMessage(south, nlohmann::json{{"type", "start_game"}});
    room.pump();
    sent = net.sent();

    const auto* d0 = findSeatDeal(sent, south, 0);
    const auto* d1 = findSeatDeal(sent, west, 1);
    REQUIRE(d0 != nullptr);
    REQUIRE(d1 != nullptr);
    CHECK((*d0)["you"].size() == 5);
    CHECK((*d1)["you"].size() == 5);
    CHECK((*d0)["counts"].get<std::vector<int>>() ==
          std::vector<int>({5, 5, 5, 5}));
    // No seat's hand is ever broadcast to the other peer.
    CHECK(findSeatDeal(sent, south, 1) == nullptr);
    CHECK(findSeatDeal(sent, west, 0) == nullptr);

    // West cannot pick for South: the error goes to West alone. Keep the deal
    // events in `sent` — pickUntilPlaying() needs the latest one.
    room.enqueueMessage(west, nlohmann::json{{"type", "pick_trump"}, {"suit", "S"}});
    room.pump();
    sent = net.sent();
    CHECK(findFor(sent, west, "error") != nullptr);
    CHECK(findFor(sent, south, "error") == nullptr);
    CHECK(room.session().phase() == Phase::TrumpSelection);

    // South picks a held suit; the 13-card deal is still private per seat.
    pickUntilPlaying(room, net, south);
    sent = net.sent();
    const auto* full0 = findSeatDeal(sent, south, 0);
    const auto* full1 = findSeatDeal(sent, west, 1);
    REQUIRE(full0 != nullptr);
    REQUIRE(full1 != nullptr);
    CHECK((*full0)["you"].size() == 13);
    CHECK((*full1)["you"].size() == 13);
    CHECK(findSeatDeal(sent, south, 1) == nullptr);
    CHECK(findSeatDeal(sent, west, 0) == nullptr);
    CHECK(findFor(sent, south, "play_start") != nullptr);
}

TEST_CASE("connect publishes seats so a lobby can show who is at the table (#23)") {
    LoopbackTransport net;
    GameRoom room(net, "", "");

    PeerId south = net.connect();
    PeerId west = net.connect();
    room.pump();

    const auto sent = net.sent();
    const auto* sSouth = findFor(sent, south, "seats");
    const auto* sWest = findFor(sent, west, "seats");
    REQUIRE(sSouth != nullptr);
    REQUIRE(sWest != nullptr);
    CHECK((*sSouth)["seats"][0].get<bool>());
    CHECK((*sSouth)["seats"][1].get<bool>());
    CHECK_FALSE((*sSouth)["seats"][2].get<bool>());
    CHECK_FALSE((*sSouth)["seats"][3].get<bool>());
    CHECK((*sWest)["seats"] == (*sSouth)["seats"]);
}

TEST_CASE("a fifth peer is a spectator until it joins a freed seat (#23)") {
    LoopbackTransport net;
    GameRoom room(net, "", "");

    std::vector<PeerId> seated;
    for (int i = 0; i < 4; ++i) seated.push_back(net.connect());
    room.pump();
    PeerId extra = net.connect();  // all four seats are taken
    room.pump();
    auto sent = net.sent();
    const auto* welcome = findFor(sent, extra, "welcome");
    REQUIRE(welcome != nullptr);
    CHECK((*welcome)["seat"] == -1);

    net.clearSent();
    room.enqueueMessage(extra, nlohmann::json{{"type", "join"}, {"seat", 2}});
    room.pump();
    CHECK(findFor(net.sent(), extra, "error") != nullptr);
    CHECK(findFor(net.sent(), extra, "joined") == nullptr);

    net.clearSent();
    net.disconnect(seated[2]);
    room.pump();
    sent = net.sent();
    const auto* freed = findFor(sent, extra, "seats");
    REQUIRE(freed != nullptr);
    CHECK_FALSE((*freed)["seats"][2].get<bool>());

    net.clearSent();
    room.enqueueMessage(extra, nlohmann::json{{"type", "join"}, {"seat", 2}});
    room.pump();
    CHECK(findFor(net.sent(), extra, "joined") != nullptr);
    CHECK(findFor(net.sent(), extra, "error") == nullptr);

    net.clearSent();
    room.enqueueMessage(seated[0], nlohmann::json{{"type", "start_game"}});
    room.pump();
    sent = net.sent();
    const auto* deal = findSeatDeal(sent, extra, 2);
    REQUIRE(deal != nullptr);  // the joined spectator now owns that hand
    CHECK((*deal)["you"].size() == 5);
    CHECK(findSeatDeal(sent, extra, 0) == nullptr);
    CHECK(findSeatDeal(sent, extra, 1) == nullptr);
    CHECK(findSeatDeal(sent, extra, 3) == nullptr);
    CHECK(findSeatDeal(sent, seated[0], 2) == nullptr);  // never broadcast a hand
}

TEST_CASE("the host routes lobby and host scenes but rejects unknown scenes (#23)") {
    LoopbackTransport net;
    GameRoom room(net, "", "");
    PeerId host = net.connect();
    room.pump();
    net.clearSent();

    room.enqueueMessage(host, nlohmann::json{{"type", "goto_scene"}, {"scene", "lobby"}});
    room.pump();
    const auto sent = net.sent();
    const auto* scene = findFor(sent, host, "scene");
    REQUIRE(scene != nullptr);
    CHECK((*scene)["name"] == "lobby");

    net.clearSent();
    room.enqueueMessage(host, nlohmann::json{{"type", "goto_scene"}, {"scene", "host"}});
    room.pump();
    const auto hostSent = net.sent();  // keep the vector alive for findFor's pointer
    const auto* hostScene = findFor(hostSent, host, "scene");
    REQUIRE(hostScene != nullptr);
    CHECK((*hostScene)["name"] == "host");

    net.clearSent();
    room.enqueueMessage(host, nlohmann::json{{"type", "goto_scene"}, {"scene", "bogus"}});
    room.pump();
    CHECK(findFor(net.sent(), host, "scene") == nullptr);
}

TEST_CASE("Bluetooth relay uses the shared framing and emits JSON messages") {
    std::vector<std::pair<PeerId, std::string>> written;
    std::vector<TransportEvent> seen;
    BluetoothRelayTransport relay(
        [&](PeerId peer, const std::string& bytes) {
            written.push_back({peer, bytes});
            return true;
        });
    relay.setHandler([&](const TransportEvent& e) { seen.push_back(e); });

    PeerId p = relay.connect();
    REQUIRE(seen.size() == 1);
    CHECK(seen[0].kind == TransportEventKind::Connected);
    CHECK(seen[0].peer == p);

    // A frame split across two JNI callbacks must be reassembled.
    const std::string frame = encodeFrame("{\"type\":\"join\",\"seat\":2}");
    relay.receive(p, frame.substr(0, 5));
    CHECK(seen.size() == 1);
    relay.receive(p, frame.substr(5));
    REQUIRE(seen.size() == 2);
    CHECK(seen[1].kind == TransportEventKind::Message);
    CHECK(nlohmann::json::parse(seen[1].text)["seat"] == 2);

    REQUIRE(relay.send(p, nlohmann::json{{"type", "joined"}, {"seat", 2}}));
    REQUIRE(written.size() == 1);
    CHECK(written[0].first == p);
    std::vector<std::string> decoded;
    CHECK(decodeFrames(written[0].second, decoded) == FrameStatus::Ok);
    REQUIRE(decoded.size() == 1);
    CHECK(nlohmann::json::parse(decoded[0])["type"] == "joined");

    // #41: RFCOMM links report breaks through the read loop, not a timeout.
    CHECK_FALSE(relay.heartbeatEnabled());
    const PeerId second = relay.connect();
    relay.receive(second, encodeFrame("{\"type\":\"ping\"}"));
    CHECK(seen.back().peer == second);  // frames route to the right connection
    relay.close(p);
    CHECK(seen.back().kind == TransportEventKind::Disconnected);
    CHECK(seen.back().peer == p);
}

TEST_CASE("lifetime stats record rounds/matches and survive a reload") {
    TempFile file("nepali_stats_test.json");
    {
        StatsStore st(file.path);
        st.recordRound({{"type", "round_over"}, {"tie", false},
                        {"winnerTeam", 0}, {"reason", "four_tens"}});
        st.recordRound({{"type", "round_over"}, {"tie", true},
                        {"winnerTeam", -1}, {"reason", "tie"}});
        st.recordMatch({{"type", "match_over"}, {"winnerTeam", 0}});
        CHECK(st.get().rounds == 2);
        CHECK(st.get().teamWins[0] == 1);
        CHECK(st.get().ties == 1);
        CHECK(st.get().sweeps == 1);
        CHECK(st.get().matches == 1);
        CHECK(st.get().matchWins[0] == 1);
    }
    {
        StatsStore st(file.path);
        st.load();
        CHECK(st.get().rounds == 2);
        CHECK(st.get().teamWins[0] == 1);
        st.reset();
        CHECK(st.get().rounds == 0);
        CHECK(st.get().matchWins[0] == 0);
    }
}

TEST_CASE("welcome carries stats and reset_stats clears them") {
    LoopbackTransport net;
    GameRoom room(net, "", "");            // no persistence in tests
    PeerId south = net.connect();
    room.pump();
    auto sent = net.sent();
    const auto* w = findFor(sent, south, "welcome");
    REQUIRE(w != nullptr);
    CHECK((*w)["stats"]["rounds"] == 0);

    net.clearSent();
    room.enqueueMessage(south, nlohmann::json{{"type", "reset_stats"}});
    room.pump();
    const auto statsSent = net.sent();
    const auto* st = findFor(statsSent, south, "stats");
    REQUIRE(st != nullptr);
    CHECK((*st)["stats"]["rounds"] == 0);
}

TEST_CASE("a reconnecting seat gets a redacted state snapshot, not another hand") {
    LoopbackTransport net;
    GameRoom room(net, "", "");
    PeerId south = net.connect();
    PeerId west = net.connect();
    room.pump();

    net.clearSent();
    room.enqueueMessage(south, nlohmann::json{{"type", "start_game"}});
    room.pump();
    auto sent = net.sent();
    REQUIRE(findSeatDeal(sent, south, 0) != nullptr);
    pickUntilPlaying(room, net, south);

    net.disconnect(west);           // seat 1 falls to the AI
    room.pump();
    PeerId rejoin = net.connect();  // auto-seated back into seat 1
    net.clearSent();
    room.pump();
    sent = net.sent();

    const auto* st = findFor(sent, rejoin, "state");
    REQUIRE(st != nullptr);
    CHECK((*st)["seat"] == 1);
    CHECK((*st)["phase"] == "playing");
    CHECK((*st)["you"].size() == 13);
    CHECK((*st)["counts"].get<std::vector<int>>().size() == 4);
    CHECK((*st)["trick"].is_array());
    CHECK(findFor(sent, south, "state") == nullptr);

    const std::string yours = (*st)["you"].dump();
    for (const auto& c : room.session().hand(0))
        CHECK(yours.find("\"" + c.id() + "\"") == std::string::npos);
}

TEST_CASE("set_rules validates input and applies the chosen rules at start_game") {
    LoopbackTransport net;
    GameRoom room(net, "", "");
    PeerId south = net.connect();
    room.pump();
    net.clearSent();

    nlohmann::json rules;
    rules["startingDealer"] = 2;
    rules["rotation"] = 1;
    rules["mustHoldTrumpSuit"] = true;
    rules["tie"] = 1;
    rules["matchTarget"] = 3;
    room.enqueueMessage(south, nlohmann::json{{"type", "set_rules"}, {"rules", rules}});
    room.pump();
    auto sent = net.sent();
    const auto* settings = findFor(sent, south, "settings");
    REQUIRE(settings != nullptr);
    CHECK((*settings)["settings"]["rules"]["startingDealer"] == 2);
    CHECK((*settings)["settings"]["rules"]["matchTarget"] == 3);
    CHECK((*settings)["settings"]["rules"]["requireFaceCard"] == true);  // on by default

    room.enqueueMessage(south, nlohmann::json{{"type", "start_game"}});
    room.pump();
    CHECK(room.session().dealer() == 2);
    CHECK(room.session().rules().rotation == DealerRotation::Clockwise);
    CHECK(room.session().rules().mustHoldTrumpSuit);
    CHECK(room.session().rules().matchTarget == 3);

    // Bad values are ignored, and a mid-game change cannot rewrite the
    // rules the current match is being played with.
    net.clearSent();
    nlohmann::json bad;
    bad["startingDealer"] = 99;
    bad["matchTarget"] = -1;
    bad["requireFaceCard"] = false;      // valid toggle still takes effect
    room.enqueueMessage(south, nlohmann::json{{"type", "set_rules"}, {"rules", bad}});
    room.pump();
    sent = net.sent();
    const auto* after = findFor(sent, south, "settings");
    REQUIRE(after != nullptr);
    CHECK((*after)["settings"]["rules"]["startingDealer"] == 2);
    CHECK((*after)["settings"]["rules"]["matchTarget"] == 3);
    CHECK((*after)["settings"]["rules"]["requireFaceCard"] == false);
    CHECK(room.session().dealer() == 2);
}

TEST_CASE("player names are validated and persisted (#4)") {
    TempFile file("nepali_settings_test.json");
    {
        SettingsStore store(file.path);
        store.load();
        CHECK(store.get().playerNames[0] == "You");
        CHECK(store.get().playerNames[2] == "Sita");
        CHECK(store.get().playerNames[3] == "Ram");

        store.setPlayerName(0, "  Aarati  ");          // trimmed
        store.setPlayerName(1, "Ba\nd\x7f" "C");       // controls dropped
        store.setPlayerName(2, "   ");                 // blank -> default
        store.setPlayerName(9, "ignored");             // bad seat
        CHECK(store.get().playerNames[0] == "Aarati");
        CHECK(store.get().playerNames[1] == "BadC");
        CHECK(store.get().playerNames[2] == "Sita");
        CHECK(store.get().playerNames[3] == "Ram");
        CHECK(store.get().toJson()["playerNames"].size() == 4);

        // #38: Devanagari (and any other non-ASCII text) cannot be shaped at runtime,
        // so it is dropped; a name with nothing left falls back to the default.
        std::string devanagari;
        for (int i = 0; i < 25; ++i) devanagari += "\xE0\xA4\xB0";  // र
        store.setPlayerName(3, devanagari);
        CHECK(store.get().playerNames[3] == "Ram");
        store.setPlayerName(3, "Ra\xE0\xA4\xB0m-9!");             // keeps letters/digits only
        CHECK(store.get().playerNames[3] == "Ram9");
        store.setPlayerName(3, std::string(30, 'x'));            // capped at 20
        CHECK(store.get().playerNames[3].size() == Settings::kMaxNameLength);
    }
    {
        SettingsStore store(file.path);
        store.load();
        CHECK(store.get().playerNames[0] == "Aarati");
        CHECK(store.get().playerNames[1] == "BadC");
    }
}

TEST_CASE("saved names with unshapeable text are converted on load (#38)") {
    TempFile file("nepali_settings_names_test.json");
    {
        std::ofstream out(file.path);
        // seat 0: Devanagari only -> default; seat 1: mixed -> Latin part kept;
        // seat 2: punctuation/control stripped; seat 3: already valid.
        out << R"({"playerNames": ["\u0930\u093e\u092e", "Hari \u0939\u0930\u093f", "S!i\tta", "Ram"]})";
    }
    {
        SettingsStore store(file.path);
        store.load();
        CHECK(store.get().playerNames[0] == "You");
        CHECK(store.get().playerNames[1] == "Hari");
        CHECK(store.get().playerNames[2] == "Sita");
        CHECK(store.get().playerNames[3] == "Ram");
    }
    {
        // The converted names were written back, so a second load sees a clean file.
        std::ifstream in(file.path);
        const nlohmann::json j = nlohmann::json::parse(in);
        CHECK(j["playerNames"][0] == "You");
        CHECK(j["playerNames"][1] == "Hari");
    }
}

TEST_CASE("set_player_name broadcasts validated names to every seat (#4)") {
    LoopbackTransport net;
    GameRoom room(net, "", "");
    PeerId south = net.connect();
    PeerId west = net.connect();
    room.pump();
    net.clearSent();

    room.enqueueMessage(south, nlohmann::json{{"type", "set_player_name"},
                                              {"seat", 0}, {"name", "  Aarati  "}});
    room.pump();
    auto sent = net.sent();
    for (PeerId peer : {south, west}) {
        const auto* settings = findFor(sent, peer, "settings");
        REQUIRE(settings != nullptr);
        CHECK((*settings)["settings"]["playerNames"][0] == "Aarati");
    }

    // Bad seat / wrong type are ignored entirely; a blank name restores the
    // friendly default and is announced like any other settings change.
    net.clearSent();
    room.enqueueMessage(south, nlohmann::json{{"type", "set_player_name"},
                                              {"seat", 4}, {"name", "Nope"}});
    room.enqueueMessage(south, nlohmann::json{{"type", "set_player_name"},
                                              {"seat", 1}, {"name", 42}});
    room.pump();
    const auto ignoredSent = net.sent();
    CHECK(findFor(ignoredSent, south, "settings") == nullptr);

    room.enqueueMessage(south, nlohmann::json{{"type", "set_player_name"},
                                              {"seat", 1}, {"name", "  "}});
    room.pump();
    sent = net.sent();
    const auto* after = findFor(sent, south, "settings");
    REQUIRE(after != nullptr);
    CHECK((*after)["settings"]["playerNames"][1] == "Hari");

    // A newcomer sees the current names in its very first event.
    net.clearSent();
    PeerId north = net.connect();
    room.pump();
    const auto welcomeSent = net.sent();
    const auto* welcome = findFor(welcomeSent, north, "welcome");
    REQUIRE(welcome != nullptr);
    CHECK((*welcome)["settings"]["playerNames"][0] == "Aarati");

    // Leave the on-disk defaults intact for other tests / the next run.
    room.enqueueMessage(south, nlohmann::json{{"type", "reset_settings"}});
    room.pump();
}

TEST_CASE("a hint goes only to the seat that asked, and only on its turn") {
    LoopbackTransport net;
    GameRoom room(net, "", "");
    PeerId south = net.connect();
    PeerId west = net.connect();
    room.pump();
    net.clearSent();
    room.enqueueMessage(south, nlohmann::json{{"type", "start_game"}});
    room.pump();

    // At the trump pause there is no card to suggest.
    room.enqueueMessage(south, nlohmann::json{{"type", "hint"}});
    room.pump();
    auto sent = net.sent();
    REQUIRE(findFor(sent, south, "error") != nullptr);
    CHECK(findFor(sent, south, "hint") == nullptr);

    pickUntilPlaying(room, net, south);
    const auto dealt = net.sent();          // keep the vector alive for the pointer
    const auto* deal = findSeatDeal(dealt, south, 0);
    REQUIRE(deal != nullptr);

    net.clearSent();
    room.enqueueMessage(south, nlohmann::json{{"type", "hint"}});
    room.pump();
    sent = net.sent();
    const auto* hint = findFor(sent, south, "hint");
    REQUIRE(hint != nullptr);
    CHECK((*hint)["seat"] == 0);
    const std::string id = (*hint)["card"].get<std::string>();
    CHECK(Card::fromId(id).valid());
    CHECK(findFor(sent, west, "hint") == nullptr);   // #25: no cross-seat leak

    bool held = false;
    for (const auto& c : (*deal)["you"])
        if (c.value("id", std::string()) == id) held = true;
    CHECK(held);

    net.clearSent();
    room.enqueueMessage(west, nlohmann::json{{"type", "hint"}});
    room.pump();
    sent = net.sent();
    CHECK(findFor(sent, west, "error") != nullptr);
    CHECK(findFor(sent, south, "hint") == nullptr);
}

TEST_CASE("a saved snapshot is offered, and resumed only on resume_game, after a restart") {
    TempFile file("nepali_snapshot_test.json");
    {
        LoopbackTransport net;
        GameRoom room(net, file.path, "");
        PeerId south = net.connect();
        room.pump();
        room.enqueueMessage(south, nlohmann::json{{"type", "start_game"}});
        room.pump();
        pickUntilPlaying(room, net, south);

        std::ifstream in(file.path);
        REQUIRE(in.good());
        const nlohmann::json disk = nlohmann::json::parse(in);
        CHECK(disk["version"] == GameSession::kSnapshotVersion);
        CHECK(disk["phase"] == "playing");
        CHECK(disk["hands"].size() == 4);       // host-side copy has every hand
        CHECK(disk["hands"][0].size() == 13);
    }
    {
        LoopbackTransport net;
        GameRoom room(net, file.path, "");          // fresh host reads the save
        CHECK(room.hasSavedGame());
        CHECK(room.session().phase() == Phase::Idle);   // NOT auto-resumed

        PeerId south = net.connect();
        net.clearSent();
        room.pump();
        const auto sent2 = net.sent();
        const auto* welcome = findFor(sent2, south, "welcome");
        REQUIRE(welcome != nullptr);
        CHECK((*welcome)["scene"] == "home");           // stays on Home after launch
        CHECK((*welcome)["resume"] == true);            // ...but offers Continue
        CHECK(findFor(sent2, south, "state") == nullptr);

        // Pressing PLAY -> "New game" -> lobby must not destroy the save.
        room.enqueueMessage(south, nlohmann::json{{"type", "goto_scene"}, {"scene", "lobby"}});
        room.pump();
        {
            std::ifstream in(file.path);
            REQUIRE(in.good());
            CHECK(nlohmann::json::parse(in)["phase"] == "playing");
        }
        CHECK(room.hasSavedGame());

        // "Continue previous game".
        net.clearSent();
        room.enqueueMessage(south, nlohmann::json{{"type", "resume_game"}});
        room.pump();
        const auto sent3 = net.sent();
        const auto* st = findFor(sent3, south, "state");
        REQUIRE(st != nullptr);
        CHECK((*st)["phase"] == "playing");
        CHECK((*st)["you"].size() == 13);
        CHECK(room.session().phase() == Phase::Playing);
        CHECK(room.session().roundNumber() == 1);
        CHECK_FALSE(room.hasSavedGame());
    }
}

TEST_CASE("start_game discards a pending saved game") {
    TempFile file("nepali_snapshot_discard_test.json");
    {
        LoopbackTransport net;
        GameRoom room(net, file.path, "");
        PeerId south = net.connect();
        room.pump();
        room.enqueueMessage(south, nlohmann::json{{"type", "start_game"}});
        room.pump();
        pickUntilPlaying(room, net, south);
    }
    LoopbackTransport net;
    GameRoom room(net, file.path, "");
    REQUIRE(room.hasSavedGame());
    PeerId south = net.connect();
    room.pump();
    room.enqueueMessage(south, nlohmann::json{{"type", "start_game"}});
    room.pump();
    CHECK_FALSE(room.hasSavedGame());
    CHECK(room.session().phase() != Phase::Idle);
    room.enqueueMessage(south, nlohmann::json{{"type", "resume_game"}});   // nothing left to resume
    room.pump();
    CHECK_FALSE(room.hasSavedGame());
}

// #31: the Android host link pumps GameRoom on its own thread. The caller
// must still see `welcome` and be able to drive the session through send().
TEST_CASE("threaded local link hosts the session off the render thread") {
    TempFile snap("nepali_threaded_snapshot.json");
    TempFile stats("nepali_threaded_stats.json");
    nepali::rl::ThreadedLocalLink link(snap.path, stats.path);
    REQUIRE(link.start());
    CHECK(link.connected());

    auto waitFor = [&](const std::string& type) {
        for (int attempt = 0; attempt < 200; ++attempt) {
            for (const auto& ev : link.drain()) {
                const nlohmann::json msg = nlohmann::json::parse(ev.text);
                if (msg.value("type", "") == type) return msg;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return nlohmann::json{};
    };

    const nlohmann::json welcome = waitFor("welcome");
    REQUIRE(welcome.is_object());
    CHECK(welcome.value("seat", -1) >= 0);

    // Commands enqueued from another thread are pumped by the host thread.
    REQUIRE(link.send(nlohmann::json{{"type", "start_game"}}));
    const nlohmann::json deal = waitFor("deal_part");
    REQUIRE(deal.is_object());
    CHECK(deal.value("type", "") == "deal_part");

    link.stop();
    CHECK_FALSE(link.connected());
}

TEST_CASE("embedded sound pack: every asset decodes to a real audio file") {
    const auto& all = embeddedSounds();
    if (all.empty()) return;  // builds without Python have no generated bank

    CHECK(all.size() == 23);  // 21 effects + 2 music formats
    for (const auto& asset : all) {
        const std::string bytes = decodeSound(asset);
        REQUIRE_FALSE(bytes.empty());
        const std::string magic = bytes.substr(0, 4);
        if (std::string(asset.ext) == ".wav") CHECK(magic == "RIFF");
        else CHECK(magic == "OggS");
    }
    CHECK(findSound("sfx/card_play_1.wav") != nullptr);
    CHECK(findSound("music/bgm_loop.ogg") != nullptr);
    CHECK(findSound("music/bgm_loop.wav") != nullptr);
    CHECK(findSound("missing.wav") == nullptr);
    CHECK(base64Decode(base64Encode(reinterpret_cast<const unsigned char*>("hey"), 3)) == "hey");
}

TEST_CASE("#33: LAN discovery advertises a table and deduplicates repeats") {
    constexpr int discoveryPort = 18787;
    DiscoveryListener listener(discoveryPort);
    REQUIRE(listener.start());
    DiscoveryBroadcaster host("Test Table", 8081, 60, discoveryPort, "127.0.0.1");
    REQUIRE(host.start());

    bool found = false;
    std::string name, ip;
    int port = 0;
    for (int i = 0; i < 50 && !found; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const auto tables = listener.tables();
        if (!tables.empty()) {
            found = true;
            name = tables[0].name;
            ip = tables[0].host;
            port = tables[0].port;
        }
    }
    CHECK(found);
    CHECK(name == "Test Table");
    CHECK(port == 8081);
    CHECK_FALSE(ip.empty());
    CHECK(listener.tables().size() == 1);  // repeated beacons are deduplicated

    host.stop();
    listener.stop();
}

TEST_CASE("#41: a heartbeat ping gets a pong without touching the game") {
    LoopbackTransport wire;
    GameRoom room(wire, "", "");
    const PeerId peer = wire.connect();
    room.onConnected(peer);
    room.pump();
    wire.clearSent();

    room.enqueueMessage(peer, nlohmann::json{{"type", "ping"}});
    room.pump();
    bool pong = false;
    for (const auto& s : wire.sent())
        if (s.msg.value("type", "") == "pong") pong = true;
    CHECK(pong);
    CHECK_FALSE(room.gameActive());  // pure heartbeat, no rules side effects

    wire.clearSent();
    room.enqueueMessage(peer, nlohmann::json{{"type", "pong"}});
    room.pump();
    CHECK(wire.sent().empty());      // a pong is not echoed back
}

namespace {
int countType(const LoopbackTransport& net, const char* type) {
    int n = 0;
    for (const auto& s : net.sent())
        if (s.msg.value("type", "") == type) ++n;
    return n;
}
}  // namespace

TEST_CASE("a connected idle human gets a response window and grace before AI takeover") {
    LoopbackTransport net;
    GameRoom room(net, "", "");
    room.setHumanTurnTimeouts(std::chrono::milliseconds(80),
                              std::chrono::milliseconds(80));

    const PeerId south = net.connect();
    const PeerId west = net.connect();
    room.pump();
    room.enqueueMessage(south, nlohmann::json{{"type", "start_game"}});
    room.pump();
    pickUntilPlaying(room, net, south);
    REQUIRE(room.session().phase() == Phase::Playing);
    REQUIRE(room.session().turn() == 0);
    REQUIRE(room.session().isHumanSeat(0));
    net.clearSent();

    // First deadline starts a second 80 ms grace period, but does not hand off.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    room.pump();
    CHECK(room.session().isHumanSeat(0));
    CHECK(countType(net, "card_played") == 0);

    // After the grace period, the seat becomes AI-controlled and plays its turn.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    room.pump();
    CHECK_FALSE(room.session().isHumanSeat(0));
    const auto sent = net.sent();
    CHECK(std::any_of(sent.begin(), sent.end(), [](const auto& event) {
        return event.msg.value("type", "") == "card_played" &&
               event.msg.value("seat", -1) == 0;
    }));
    (void)west;
}

TEST_CASE("paced AI plays one card per deadline and never blocks pump()") {
    LoopbackTransport net;
    GameRoom room(net, "", "");
    room.setAiPacing(40, 40);
    CHECK(room.aiPaced());

    const PeerId peer = net.connect();
    room.pump();                                   // seat 0 = the only human
    net.clearSent();
    room.enqueueMessage(peer, nlohmann::json{{"type", "start_game"}});
    room.pump();
    pickUntilPlaying(room, net, peer);
    REQUIRE(room.session().phase() == Phase::Playing);

    // Nothing is auto-played in the burst: AI seats before the human wait.
    CHECK(countType(net, "card_played") == 0);

    // Drive the host for ~2 s of wall clock. pump() must return promptly and
    // each AI card must arrive on its own pump, never several at once.
    int total = 0;
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start < std::chrono::milliseconds(1500) &&
           !(room.session().turn() == 0 && room.session().phase() == Phase::Playing &&
             total >= 1)) {
        net.clearSent();
        const auto t0 = std::chrono::steady_clock::now();
        room.pump();
        CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(30));
        const int played = countType(net, "card_played");
        CHECK(played <= 1);
        total += played;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    // The human is either on the move or the AI seats before them have played.
    CHECK((room.session().turn() == 0 || total >= 1));
}
