// client_rl/i18n.cpp — string table ported from ui/game.html's I18N object.
#include "i18n.hpp"

#include <unordered_map>

namespace nepali {
namespace rl {
namespace {

using Table = std::unordered_map<std::string, std::string>;

const Table kEnglish = {
    {"play", "PLAY"}, {"settings", "SETTINGS"}, {"stats", "STATS"},
    {"back", "< Back"}, {"leave", "Leave Game"}, {"leaveTitle", "Leave Game?"},
    {"leaveBody", "Return to the main menu?"}, {"yes", "Yes"}, {"no", "No"},
    {"reset", "Reset to Defaults"}, {"music", "Music Volume"}, {"sfx", "Sound FX"},
    {"speed", "Game Speed"}, {"language", "Language"}, {"yourName", "Your name"},
    {"yourTurn", "YOUR TURN"}, {"roundOver", "Round Over"}, {"playAgain", "Play Again"},
    {"home", "Home"}, {"you", "You"}, {"p1", "Player 1"}, {"p2", "Player 2"},
    {"p3", "Player 3"}, {"notTurn", "Not your turn"}, {"hint", "Hint"},
    {"hintSuggested", "Suggested card highlighted"},
    {"mustFollow", "You must follow suit"}, {"pickTrump", "PICK TRUMP"},
    {"pickTrumpBody", "Choose a suit from your five cards"}, {"trumpIs", "Trump is"},
    {"tie", "Tie"}, {"sameDealer", "Same dealer deals again"},
    {"yourTeamWins", "Your team wins!"}, {"opponentsWin", "Opponents win"},
    {"tensResult", "Tens - Your team"}, {"sweep", "All four 10s - sweep!"},
    {"nextRound", "Next Round"}, {"matchLength", "Rounds to win (sweep = one)"},
    {"unlimited", "Unlimited"}, {"startingDealer", "Starting dealer"},
    {"dealerRotation", "Dealer rotation"}, {"tieRule", "On tie"},
    {"holdTrump", "Hold suit to name trump"},
    {"requireFace", "Redeal without J/Q/K/A"}, {"aiDifficulty", "AI difficulty"},
    {"aiMemory", "AI memory (tricks)"}, {"tricks", "tricks"},
    {"easy", "Easy"}, {"normal", "Normal"}, {"hard", "Hard"}, {"match", "MATCH"},
    {"firstTo", "first to"}, {"matchOver", "Match Over"}, {"newMatch", "New Match"},
    {"youWonMatch", "You won the match!"},
    {"opponentsWonMatch", "Opponents won the match"},
    {"matchResult", "Rounds won - You"}, {"statsTitle", "Statistics"},
    {"roundsPlayed", "Rounds played"}, {"yourWins", "Your wins"},
    {"opponentWins", "Opponent wins"}, {"winRate", "Your win rate"},
    {"ties", "Ties"}, {"sweeps", "Sweeps"},
    {"matchesWon", "Matches won (you : opponents)"},
    {"recentRounds", "Recent rounds"}, {"noRounds", "No rounds played yet"}, {"resetStats", "Reset Stats"},
    {"yourTeam", "Your team"}, {"opponents", "Opponents"}, {"tens", "Tens"},
    {"sweepShort", "sweep"}, {"cardsWon", "Cards won"}, {"connected", "Connected"},
    {"disconnected", "Connecting... - start the host with --tcp-port"},
    {"south", "South"}, {"west", "West"}, {"north", "North"}, {"east", "East"},
    {"round", "Round"}, {"dealer", "Dealer"}, {"trump", "TRUMP"},
    {"online", "ONLINE"}, {"offline", "OFFLINE"},
    {"lastTrick", "LAST TRICK"},
    {"theme", "TABLE THEME"}, {"themeEmerald", "Emerald"},
    {"themeMidnight", "Midnight"}, {"themeCrimson", "Crimson"},
    // Snapshot keys the px UI uses but the earlier client table did not (#P4).
    {"westName", "West (AI)"}, {"northName", "North (partner)"},
    {"eastName", "East (AI)"}, {"roundLabel", "ROUND"},
    {"trickArea", "TRICK AREA"},
    {"teamVs", "Your Team vs Opponents · dealer:"},
    // #9: How to play screen. Short, self-contained lines so the atlas can bake
    // each one and the px renderer can wrap them in the same panel everywhere.
    {"howTo", "HOW TO PLAY"}, {"howToGoal", "Goal"},
    {"howToGoalBody", "Take 3 of the 4 tens with your partner. All 4 is a sweep."},
    {"howToTeams", "Teams"},
    {"howToTeamsBody", "South + North vs West + East. Your partner is North."},
    {"howToDeal", "Deal & trump"},
    {"howToDealBody", "5 cards each; the player right of the dealer names any suit as trump. 8 more each (13 total) — that picker leads trick 1."},
    {"howToPlay", "Playing a trick"},
    {"howToPlayBody", "Follow suit if you can. If void, play any card; trumping is optional and trump may be led anytime. Highest trump wins, else highest of the led suit."},
    {"howToWin", "Winning a round"},
    {"howToWinBody", "3 tens wins the round. A 2–2 tie after 13 tricks redeals with the same dealer."},
    {"howToMatch", "Matches (optional)"},
    {"howToMatchBody", "First to N rounds: every win counts as one, even a sweep."},
    {"howToTip", "No bidding, no points — just tricks and tens."},
    // #23: lobby (seat occupancy comes from GameRoom, not from these strings).
    {"lobby", "LOBBY"},
    {"lobbyBody", "Empty seats are played by AI. Friends can join from another device."},
    {"startGame", "START GAME"}, {"open", "OPEN · TAP TO JOIN"}, {"joined", "JOINED"},
    {"ai", "AI"}, {"friend", "Friend"}, {"seatOpen", "Open"},
    {"waiting", "Waiting for players…"}, {"waitingPlayers", "Waiting for players"},
    {"hostLocal", "HOSTING ON THIS DEVICE"}, {"players", "PLAYERS"},
    // #19: scrollable game log.
    {"log", "LOG"}, {"gameLog", "GAME LOG"}, {"logEmpty", "No plays yet"},
    {"close", "CLOSE"}, {"played", "played"}, {"wonWith", "won with"},
    {"namedTrump", "named trump"}, {"won", "won"}, {"trick", "Trick"},
    // #12: host address + join QR on Home.
    {"host", "HOST"}, {"scanToJoin", "Scan to join (browser)"},
    {"copyIp", "Copy IP"}, {"copyUrl", "Copy URL"}, {"copied", "Copied to clipboard"},
    {"noLan", "No LAN address"}, {"nativeTcp", "Native TCP"},
    // #34: hotspot helper on Home.
    {"hotspotOn", "HOTSPOT ON — friends join this Wi-Fi"},
    {"hotspotOff", "No hotspot detected. To share with friends:"},
    {"hotspotIp", "IP"},
    {"hotspotStep1", "Open Settings → Hotspot"},
    {"hotspotStep2", "Turn on Personal Hotspot"},
    {"hotspotStep3", "Friends join this network"},
    {"hotspotWarn", "If joining fails, the network may block device-to-device traffic."},
    // #24: join by IP / short code on Home.
    {"join", "JOIN"}, {"joinTitle", "JOIN A GAME"},
    {"joinHint", "Enter the host's IP or a short code, then connect:"},
    {"joinAddress", "IP / CODE"}, {"joinConnect", "CONNECT"},
    {"joinBad", "Invalid address or code"}, {"joinConnecting", "Connecting…"},
    // Splash screen: status lines follow the pre-warm order, then tips.
    {"splashHome", "Setting the table..."}, {"splashLobby", "Gathering players..."},
    {"splashHost", "Preparing the host room..."}, {"splashSettings", "Tuning the settings..."},
    {"splashStats", "Counting the scores..."}, {"splashHowTo", "Reading the rules..."},
    {"splashJoin", "Opening the join screen..."}, {"splashReady", "Ready!"},
    {"splashSkip", "Tap to skip"}, {"splashTip", "Tip"},
    {"splashEngine", "Powered by raylib"},
    {"splashTip1", "Follow the led suit if you can; if not, play any card."},
    {"splashTip2", "Win three 10s and your team wins at once."},
    {"splashTip3", "All four 10s is a sweep!"},
    {"splashTip4", "The player right of the dealer picks trump."},
    {"splashTip5", "Trump can be led at any time."},
    {"splashTip6", "Tied on tens? Most captured cards wins."},
};

const Table kNepali = {
    {"play", "खेल सुरु"}, {"settings", "सेटिङ"}, {"stats", "तथ्याङ्क"},
    {"back", "< फर्कनुहोस्"}, {"leave", "खेल छोड्नुहोस्"},
    {"leaveTitle", "खेल छोड्नुहोस्?"}, {"leaveBody", "मुख्य मेनुमा फर्कनुहुन्छ?"},
    {"yes", "हो"}, {"no", "होइन"}, {"reset", "पूर्वनिर्धारितमा फर्काउनुहोस्"},
    {"music", "सङ्गीत भोल्युम"}, {"sfx", "ध्वनि प्रभाव"}, {"speed", "खेल गति"},
    {"language", "भाषा"}, {"yourName", "तपाईंको नाम"}, {"yourTurn", "तपाईंको पालो"},
    {"roundOver", "चरण समाप्त"}, {"playAgain", "फेरि खेल्नुहोस्"},
    {"home", "गृह"}, {"you", "तपाईं"}, {"p1", "खेलाडी १"}, {"p2", "खेलाडी २"},
    {"p3", "खेलाडी ३"}, {"notTurn", "तपाईंको पालो होइन"}, {"hint", "सुझाव"},
    {"hintSuggested", "सुझाव गरिएको कार्ड हाइलाइट गरियो"},
    {"mustFollow", "तपाईंले फलो गर्नुपर्छ"}, {"pickTrump", "ट्रम्प छान्नुहोस्"},
    {"pickTrumpBody", "आफ्नो पाँच कार्डबाट रंग छान्नुहोस्"},
    {"trumpIs", "ट्रम्प"}, {"tie", "बराबरी"}, {"sameDealer", "उही डिलरले फेरि बाँड्छ"},
    {"yourTeamWins", "तपाईंको टोली विजयी!"}, {"opponentsWin", "प्रतिद्वन्द्वी विजयी"},
    {"tensResult", "दस - तपाईं"}, {"sweep", "चारै दस - स्वीप!"},
    {"nextRound", "अर्को राउन्ड"}, {"matchLength", "जित्नुपर्ने राउन्ड"},
    {"unlimited", "असीमित"}, {"startingDealer", "सुरुको डिलर"},
    {"dealerRotation", "डिलर घुमाइ"}, {"tieRule", "बराबरीमा"},
    {"holdTrump", "भएको रंग मात्र ट्रम्प"},
    {"requireFace", "J/Q/K/A नभए फेरि बाँड्नुहोस्"},
    {"aiDifficulty", "कम्प्युटर स्तर"},
    {"aiMemory", "कम्प्युटर सम्झना"}, {"tricks", "ट्रिक"},
    {"easy", "सजिलो"}, {"normal", "सामान्य"},
    {"hard", "कठिन"}, {"match", "म्याच"}, {"firstTo", "पहिले"},
    {"matchOver", "म्याच समाप्त"}, {"newMatch", "नयाँ म्याच"},
    {"youWonMatch", "तपाईंले म्याच जित्नुभयो!"},
    {"opponentsWonMatch", "प्रतिद्वन्द्वीले म्याच जिते"},
    {"matchResult", "जितेको राउन्ड - तपाईं"}, {"statsTitle", "तथ्याङ्क"},
    {"roundsPlayed", "खेलेको राउन्ड"}, {"yourWins", "तपाईंको जित"},
    {"opponentWins", "प्रतिद्वन्द्वीको जित"}, {"winRate", "तपाईंको जित दर"},
    {"ties", "बराबरी"}, {"sweeps", "स्वीप"},
    {"matchesWon", "जितेको म्याच (तपाईं : प्रतिद्वन्द्वी)"},
    {"recentRounds", "हालका राउन्ड"}, {"resetStats", "तथ्याङ्क मेटाउनुहोस्"},
    {"yourTeam", "तपाईंको टोली"}, {"opponents", "प्रतिद्वन्द्वी"}, {"tens", "दस"},
    {"sweepShort", "स्वीप"}, {"cardsWon", "कार्ड"}, {"connected", "जोडियो"},
    {"disconnected", "जोड्दै... - होस्टलाई --tcp-port चलाउनुहोस्"},
    {"south", "दक्षिण"}, {"west", "पश्चिम"}, {"north", "उत्तर"}, {"east", "पूर्व"},
    {"round", "राउन्ड"}, {"dealer", "डिलर"}, {"trump", "ट्रम्प"},
    {"online", "अनलाइन"}, {"offline", "अफलाइन"},
    {"lastTrick", "अघिल्लो ट्रिक"},
    {"theme", "टेबुल रङ"}, {"themeEmerald", "हरियो"},
    {"themeMidnight", "निलो"}, {"themeCrimson", "रातो"},
    {"westName", "पश्चिम (कम्प्युटर)"}, {"northName", "उत्तर (साथी)"},
    {"eastName", "पूर्व (कम्प्युटर)"}, {"roundLabel", "राउन्ड"},
    {"trickArea", "ट्रिक क्षेत्र"},
    {"teamVs", "तपाईंको टोली बनाम प्रतिद्वन्द्वी · डिलर:"},
    {"howTo", "कसरी खेल्ने"}, {"howToGoal", "लक्ष्य"},
    {"howToGoalBody", "आफ्नो साथीसँग चारमध्ये तीन दस जित्नुहोस्। चारै जिते स्वीप हुन्छ।"},
    {"howToTeams", "टोली"},
    {"howToTeamsBody", "दक्षिण + उत्तर बनाम पश्चिम + पूर्व। तपाईंको साथी उत्तर हो।"},
    {"howToDeal", "बाँड्नु र ट्रम्प"},
    {"howToDealBody", "प्रत्येकलाई ५ कार्ड; डिलरको दायाँले जुनसुकै रंग ट्रम्प छान्छ। फेरि ८ कार्ड (जम्मा १३)। उसले पहिलो ट्रिक सुरु गर्छ।"},
    {"howToPlay", "ट्रिक खेल्ने तरिका"},
    {"howToPlayBody", "सकेसम्म सुरु गरिएको रंग फलो गर्नुपर्छ। नभए जुनसुकै कार्ड खेल्न सकिन्छ; ट्रम्प गर्नु अनिवार्य होइन र ट्रम्प जुनसुकै बेला सुरु गर्न सकिन्छ। ठूलो ट्रम्पले जित्छ, नभए सुरु रंगको ठूलो कार्डले।"},
    {"howToWin", "राउन्ड जित्ने तरिका"},
    {"howToWinBody", "तीन दस जित्ने टोली विजयी। १३ ट्रिकपछि २–२ भए उही डिलरले फेरि बाँड्छ।"},
    {"howToMatch", "म्याच (वैकल्पिक)"},
    {"howToMatchBody", "पहिले N राउन्ड जित्ने म्याच: हरेक जित एक गणना, स्वीप पनि एक।"},
    {"howToTip", "बोली र अंक छैन — केवल ट्रिक र दस।"},
    // #23: lobby.
    {"lobby", "लबी"},
    {"lobbyBody", "खाली सिट कम्प्युटरले खेल्छ। साथीहरू अर्को यन्त्रबाट जोडिन सक्छन्।"},
    {"startGame", "खेल सुरु गर्नुहोस्"}, {"open", "खाली — जोड्न ट्याप गर्नुहोस्"},
    {"joined", "जोडियो"}, {"ai", "कम्प्युटर"}, {"friend", "साथी"}, {"seatOpen", "खाली"},
    {"waiting", "खेलाडीहरूको प्रतीक्षामा…"}, {"waitingPlayers", "खेलाडीहरूको प्रतीक्षामा"},
    {"hostLocal", "यस यन्त्रमा होस्ट गर्दै"},
    {"players", "खेलाडी"},
    // #19: scrollable game log.
    {"log", "विवरण"}, {"gameLog", "खेल विवरण"},
    {"logEmpty", "अहिलेसम्म केही खेलिएको छैन"}, {"close", "बन्द"},
    {"played", "खेले"}, {"wonWith", "सँग जित्यो"}, {"namedTrump", "ट्रम्प छाने"},
    {"won", "जित्यो"}, {"trick", "ट्रिक"},
    // #12: host address + join QR on Home.
    {"host", "होस्ट"}, {"scanToJoin", "जोड्न स्क्यान गर्नुहोस् (ब्राउजर)"},
    {"copyIp", "IP प्रतिलिपि"}, {"copyUrl", "URL प्रतिलिपि"}, {"copied", "क्लिपबोर्डमा प्रतिलिपि भयो"},
    {"noLan", "LAN ठेगाना छैन"}, {"nativeTcp", "नेटिभ TCP"},
    // #34: hotspot helper on Home.
    {"hotspotOn", "हटस्पट चलिरहेछ — साथीहरू यही Wi-Fi मा जोडिनुहोस्"},
    {"hotspotOff", "हटस्पट भेटिएन। साथीहरूसँग खेल्न:"},
    {"hotspotIp", "आईपी"},
    {"hotspotStep1", "सेटिङ्ग्स → हटस्पट खोल्नुहोस्"},
    {"hotspotStep2", "पर्सनल हटस्पट अन गर्नुहोस्"},
    {"hotspotStep3", "साथीहरू यही नेटवर्कमा जोडिनुहोस्"},
    {"hotspotWarn", "जोडिन नसके नेटवर्कले यन्त्र-बीच ट्राफिक रोकिरहेको हुन सक्छ।"},
    // #24: join by IP / short code on Home.
    {"join", "जोड्नुहोस्"}, {"joinTitle", "खेलमा जोडिनुहोस्"},
    {"joinHint", "होस्टको IP वा छोटो कोड लेख्नुहोस्, त्यसपछि जडान गर्नुहोस्:"},
    {"joinAddress", "IP / कोड"}, {"joinConnect", "जडान गर्नुहोस्"},
    {"joinBad", "ठेगाना वा कोड मान्य छैन"}, {"joinConnecting", "जडान हुँदैछ…"},
    // Splash screen: status lines follow the pre-warm order, then tips.
    {"splashHome", "टेबल सजाउँदै…"}, {"splashLobby", "खेलाडीहरू जम्मा गर्दै…"},
    {"splashHost", "होस्ट कोठा तयार गर्दै…"}, {"splashSettings", "सेटिङ्ग्स मिलाउँदै…"},
    {"splashStats", "स्कोर गन्दै…"}, {"splashHowTo", "नियम पढ्दै…"},
    {"splashJoin", "जोड्ने स्क्रिन खोल्दै…"}, {"splashReady", "तयार!"},
    {"splashSkip", "छोड्न ट्याप गर्नुहोस्"}, {"splashTip", "सुझाव"},
    {"splashEngine", "raylib द्वारा सञ्चालित"},
    {"splashTip1", "सकेसम्म सुरु भएकै रङ फलो गर्नुहोस्; नभए जुनसुकै पत्ता खेल्न सकिन्छ।"},
    {"splashTip2", "तीन वटा दस जित्नुभयो भने तपाईंको टोली तुरुन्तै जित्छ।"},
    {"splashTip3", "चारै दस जित्नु स्वीप हो!"},
    {"splashTip4", "डिलरको दायाँका खेलाडीले ट्रम्प छान्छन्।"},
    {"splashTip5", "ट्रम्पको पत्ता जुनसुकै बेला चलाउन सकिन्छ।"},
    {"splashTip6", "दुई–दुई दस भए, बढी पत्ता जितेको टोली विजयी हुन्छ।"},
};

const std::string kEmpty;

}  // namespace

const std::string& tr(const std::string& language, const std::string& key) {
    const Table& table = (language == "Nepali") ? kNepali : kEnglish;
    auto it = table.find(key);
    if (it != table.end()) return it->second;
    it = kEnglish.find(key);
    return it == kEnglish.end() ? kEmpty : it->second;
}

}  // namespace rl
}  // namespace nepali
