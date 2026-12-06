#include <catch2/catch_test_macros.hpp>

#include "MainWindow.h"
#include "TableFixtures.h"
#include "WindowDriving.h"
#include "core/GameSnapshot.h"
#include "engine/Prompts.h"
#include "paint/Avatars.h"
#include "paint/Theme.h"
#include "table/BidBubbleItem.h"
#include "table/BidStripItem.h"
#include "table/CardItem.h"
#include "table/HandItem.h"
#include "table/RackItem.h"
#include "table/TableScene.h"
#include "table/TableView.h"
#include "table/TrickPanelItem.h"
#include "ui/DropdownMenu.h"
#include "ui/GameOverPanel.h"
#include "ui/HistorySheet.h"
#include "ui/LanguageDialog.h"
#include "ui/LastTrickSheet.h"
#include "ui/MenuBar.h"
#include "ui/NewGameDialog.h"
#include "ui/PauseOverlay.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/SettingsSheet.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QGraphicsItem>
#include <QGraphicsSceneHoverEvent>
#include <QLineEdit>
#include <QList>
#include <QPainter>
#include <QPixmap>
#include <QPointF>
#include <QPushButton>
#include <QRadioButton>
#include <QRectF>
#include <QSize>
#include <QSlider>
#include <QSpinBox>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QTranslator>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Screenshots of the real window to compare with the mock-up's pictures. A tool, not a test: its
// tag is hidden, so a bare run and ctest skip it. It is in the test binary for the offscreen
// QApplication TestApp.cpp builds and the card art, which a separate target would compile again.
namespace
{
using driving::answerModalStrictly;
using driving::clickBid;
using driving::DialogAnswer;
using driving::need;
using driving::pump;
using driving::pumpUntil;

// What a picture is expected to show, read back off the scene's snapshot. The decision count is
// only as good as its assumptions, such as the engine prompting for a forced card, and a change in
// one would move every picture with nothing failing; so each capture states its moment.
struct Moment
{
    unsigned int round;  // 1-based
    unsigned int trick;  // 1-based; 0 while the round is still bidding
    std::size_t onTable; // cards already played to this trick
    std::size_t inHand;  // the human's
};

struct Capture
{
    const char* file;

    // How many decisions the human makes before the picture is taken: 0 is the first bid of round
    // 1, and bids and cards both count. The human answers by a fixed rule on a fixed deal, so the
    // same count is the same moment of the same game on every run.
    int decisions;

    Moment expected;
};

// One game per seat count, and each game takes every picture it has a moment for: the bidding shot
// and the 6-player table are the same seeded game, so it is dealt and played once. Captures run in
// decision order.
struct Game
{
    int players;
    std::vector<Capture> captures;
};

// Each table shot is the human's turn with every opponent's card down, so each seat's played card
// has a position to compare. table-4-players.jpg is that kind of moment, but round 9, trick 3 of 6
// where the 4-player shot is round 8, trick 2 of 5. The bidding shot is round 1's opening bid.
const std::vector<Game> games = {
    { 3, { { "table-3-players.png", 26, { 8, 2, 2, 5 } } } },
    { 4,
      { { "table-4-players.png", 22, { 8, 2, 3, 4 } },
        // Round 11 is the first round of 8: nine bids on offer.
        { "bidding-8-cards.png", 41, { 11, 0, 0, 8 } } } },
    { 5, { { "table-5-players.png", 24, { 9, 2, 4, 4 } } } },
    { 6, { { "bidding.png", 0, { 1, 0, 0, 1 } }, { "table-6-players.png", 26, { 10, 2, 5, 4 } } } },
};

// Every setting the dialog offers, spelled out rather than taken from newgame::defaults(): a
// default that moves, such as the structure, the forehead rounds or a stock name, would move every
// picture with nothing failing, and a before and an after would be two different games.
newgame::Config shotConfig(int players)
{
    static const std::vector<PlayerProfile> opponents = { { "Ana", Gender::Female },
                                                          { "Bogdan", Gender::Male },
                                                          { "Cristina", Gender::Female },
                                                          { "Dan", Gender::Male },
                                                          { "Elena", Gender::Female } };

    newgame::Config config;
    config.spectator = false;

    // Not the mock-up's "You", which is a name to replace rather than a label; NewGameDialog's
    // default is "Player" for the same reason.
    config.human = PlayerProfile{ "Player", Gender::Male };

    for(int i = 0; i < players - 1; i++)
    {
        config.bots.push_back(opponents.at(static_cast<std::size_t>(i)));
        // LowRisk and Ducking draw nothing, which is GameFixtures.h's rule for a game that has to
        // repeat. The defaults include a Reckoner, which samples: seeded it replays, but it is
        // slow.
        config.botLevels.push_back(i % 2 == 0 ? newgame::BotLevel::LowRisk
                                              : newgame::BotLevel::Ducking);
    }

    config.structure = romanian_whist::GameStructure::S_181;
    // Kept on, so four seats deal 26 rounds where the mock-up's 24 leaves out the two appended
    // ones.
    config.endWithForeheadAndHidden = true;
    config.all1GamesAreForehead = false;
    config.shuffleSeed = 42u;
    config.botSpeed = newgame::FastestSpeed;
    config.waitAfterEachRound = false;

    return config;
}

// The fields of `got` that are not what `want` asked for, by name. A field added to newgame::Config
// that changes the game has to be added here, or the dialog is free to deal it at any value.
QStringList differences(const newgame::Config& want, const newgame::Config& got)
{
    QStringList wrong;

    const auto compare = [&wrong](bool same, const char* field)
    {
        if(!same)
            wrong << QString::fromUtf8(field);
    };

    compare(want.spectator == got.spectator, "spectator");
    compare(want.human == got.human, "human");
    compare(want.bots == got.bots, "bots");
    compare(want.botLevels == got.botLevels, "botLevels");
    compare(want.structure == got.structure, "structure");
    compare(want.endWithForeheadAndHidden == got.endWithForeheadAndHidden,
            "endWithForeheadAndHidden");
    compare(want.all1GamesAreForehead == got.all1GamesAreForehead, "all1GamesAreForehead");
    compare(want.shuffleSeed == got.shuffleSeed, "shuffleSeed");
    compare(want.botSpeed == got.botSpeed, "botSpeed");
    compare(want.waitAfterEachRound == got.waitAfterEachRound, "waitAfterEachRound");

    return wrong;
}

// Sets the dialog to `want` control by control, then reads back what it would deal and deals it.
void fillShotDialog(NewGameDialog& dialog, DialogAnswer& answer, const newgame::Config& want)
{
    if(QRadioButton* playing = need<QRadioButton>(dialog, QStringLiteral("playing"), answer))
        playing->setChecked(true);

    if(QLineEdit* name = need<QLineEdit>(dialog, QStringLiteral("humanName"), answer))
        name->setText(QString::fromStdString(want.human.name));

    // The index is the enum's own value: Male, then Female.
    if(QComboBox* gender = need<QComboBox>(dialog, QStringLiteral("humanGender"), answer))
        gender->setCurrentIndex(static_cast<int>(want.human.gender));

    // Before the rows: they follow the opponent count.
    if(QSlider* opponents = need<QSlider>(dialog, QStringLiteral("opponents"), answer))
        opponents->setValue(static_cast<int>(want.bots.size()));

    // The name last: a new gender or level draws a new name for a row that still shows the one
    // drawn for it, which could be the very name wanted here.
    for(std::size_t i = 0; i < want.bots.size(); i++)
    {
        if(QComboBox* gender = need<QComboBox>(dialog, QStringLiteral("botGender%1").arg(i),
                                               answer))
            gender->setCurrentIndex(static_cast<int>(want.bots.at(i).gender));

        // The index is the enum's own value, which is what BotLevels is ordered by.
        if(QComboBox* level = need<QComboBox>(dialog, QStringLiteral("botLevel%1").arg(i), answer))
            level->setCurrentIndex(static_cast<int>(want.botLevels.at(i)));

        if(QLineEdit* name = need<QLineEdit>(dialog, QStringLiteral("botName%1").arg(i), answer))
            name->setText(QString::fromStdString(want.bots.at(i).name));
    }

    const QString structure = want.structure == romanian_whist::GameStructure::S_181
                                ? QStringLiteral("structure181")
                                : QStringLiteral("structure818");

    if(QRadioButton* button = need<QRadioButton>(dialog, structure, answer))
        button->setChecked(true);

    if(QCheckBox* box = need<QCheckBox>(dialog, QStringLiteral("foreheadAndHidden"), answer))
        box->setChecked(want.endWithForeheadAndHidden);

    if(QCheckBox* box = need<QCheckBox>(dialog, QStringLiteral("allOnesForehead"), answer))
        box->setChecked(want.all1GamesAreForehead);

    if(QSlider* speed = need<QSlider>(dialog, QStringLiteral("speed"), answer))
        speed->setValue(want.botSpeed);

    if(QCheckBox* wait = need<QCheckBox>(dialog, QStringLiteral("waitEachRound"), answer))
        wait->setChecked(want.waitAfterEachRound);

    if(QCheckBox* fixedDeal = need<QCheckBox>(dialog, QStringLiteral("fixedDeal"), answer))
        fixedDeal->setChecked(want.shuffleSeed.has_value());

    if(QSpinBox* seed = need<QSpinBox>(dialog, QStringLiteral("seed"), answer);
       seed && want.shuffleSeed)
        seed->setValue(static_cast<int>(*want.shuffleSeed));

    // A control that is there but no longer feeds its setting, which only the dialog's own config()
    // can show; need() has already named the controls that are gone.
    for(const QString& field : differences(want, dialog.config()))
        answer.problems << QStringLiteral("the dialog would deal a different %1").arg(field);

    QPushButton* deal = need<QPushButton>(dialog, QStringLiteral("deal"), answer);

    if(!deal || !answer.problems.isEmpty())
    {
        dialog.reject();
        return;
    }

    if(!deal->isEnabled())
    {
        answer.problems << QStringLiteral("Deal is disabled: %1")
                               .arg(newgame::firstError(dialog.config())
                                        .value_or(QStringLiteral("no reason given")));
        dialog.reject();
        return;
    }

    // Clicked, not done(Accepted), so the dialog's own gate applies: a config it would refuse is
    // reported above, not dealt anyway and surfacing as a timeout at decision 0.
    deal->click();
}

// The first slot a click would play, or nothing when the hand is not asking.
std::optional<std::size_t> firstPlayableSlot(const HandItem& hand)
{
    for(std::size_t slot = 0; slot < hand.slotCount(); slot++)
    {
        if(hand.isPlayable(slot))
            return slot;
    }

    return std::nullopt;
}

// Clicks the lowest bid the strip offers, through the scene as a player clicks it. Walked up from
// 0: the strip strikes out the forbidden bid rather than leaving it out, so the first one it offers
// is the lowest legal.
bool clickLowestBid(BidStripItem& strip)
{
    for(unsigned int bet = 0; bet <= strip.fields().highest; bet++)
    {
        if(bidstrip::offers(strip.fields(), bet))
            return clickBid(strip, bet);
    }

    return false;
}

// The moment, as words, for the line beside each picture and for every failure.
std::string describe(const std::shared_ptr<const GameSnapshot>& s)
{
    if(!s)
        return "no frame yet";

    return "round " + std::to_string(s->roundNumber) + " of " + std::to_string(s->roundCount)
         + ", trick " + std::to_string(s->trickNumber) + " of " + std::to_string(s->trickCount)
         + ", " + std::to_string(s->table.size()) + " on the table, "
         + std::to_string(s->hand.size()) + " in hand";
}

void capture(MainWindow& window, const TableScene& scene, const Capture& shot, const QString& dir)
{
    // The engine is parked on the prompt, so nothing moves while the last frame
    // settles.
    pump(200);

    const std::shared_ptr<const GameSnapshot> s = scene.lastSnapshot();
    REQUIRE(s != nullptr);

    // No bid bubbles: the game is played at the bots' top speed, so this round's bids are a few
    // milliseconds old and still being said, for 1.5 s even with motion off. The mock-up's pictures
    // show the table between bids.
    for(std::size_t seat = 0; seat < s->seats.size(); seat++)
    {
        if(BidBubbleItem* bubble = scene.bidBubble(seat))
            bubble->dismiss();
    }

    const QPixmap picture = window.grab();
    const QString path = QDir(dir).filePath(QString::fromUtf8(shot.file));
    REQUIRE(picture.save(path));

    std::cout << path.toStdString() << ": " << describe(s) << '\n';

    // Every check below comes after the save: a picture of the wrong moment, or at the wrong size,
    // is still the thing to look at when working out why.
    INFO(shot.file << " shows " << describe(s));
    CHECK(s->roundNumber == shot.expected.round);
    CHECK(s->trickNumber == shot.expected.trick);
    CHECK(s->table.size() == shot.expected.onTable);
    CHECK(s->hand.size() == shot.expected.inHand);
    CHECK(s->activeSeat == s->humanSeat);

    // Logical pixels: grab() returns device pixels, so at a device pixel ratio of 2 a correct
    // window is a 3840x2160 picture. This is for a window the window manager clamped, which is not
    // comparable and is reported with the size it got.
    const QSize logical = picture.deviceIndependentSize().toSize();
    INFO("logical size " << logical.width() << "x" << logical.height());
    CHECK(logical == QSize(1920, 1080));
}
}

namespace
{
// Where the pictures go: `WHIST_SHOTS_DIR=/some/dir ./build/tests/desktop_tests "[.screenshot]"`
// sets it, and shots/ under the current directory, which .gitignore keeps out of a commit, is the
// default.
QString shotsDirectory()
{
    // An empty variable counts as unset: qEnvironmentVariable()'s default applies only to one that
    // is not there, so an empty one would hand mkpath() an empty string.
    return qEnvironmentVariableIsEmpty("WHIST_SHOTS_DIR") ? QStringLiteral("shots")
                                                          : qEnvironmentVariable("WHIST_SHOTS_DIR");
}
}

namespace
{
// WHIST_SHOTS_QM: a compiled translation to take the pictures in, such as the build's
// romanian_whist_desktop_ro_RO.qm; unset, they are in the source language. Declared first in a test
// case, so it is installed before the first window and outlives every window the case builds.
class ShotsTranslation
{
public:
    ShotsTranslation()
    {
        if(qEnvironmentVariableIsEmpty("WHIST_SHOTS_QM"))
            return;

        INFO("WHIST_SHOTS_QM=" << qEnvironmentVariable("WHIST_SHOTS_QM").toStdString());
        REQUIRE(translator.load(qEnvironmentVariable("WHIST_SHOTS_QM")));

        installed = QCoreApplication::installTranslator(&translator);
        REQUIRE(installed);
    }

    // Taken out again so a case run after the pictures, as in `"[.screenshot],[bubble]"`, is not
    // turned into Romanian: those assert English.
    ~ShotsTranslation()
    {
        if(installed)
            QCoreApplication::removeTranslator(&translator);
    }

    ShotsTranslation(const ShotsTranslation&) = delete;
    ShotsTranslation& operator=(const ShotsTranslation&) = delete;

private:
    QTranslator translator;
    bool installed = false;
};
}

TEST_CASE("Screenshots of games of three to six players", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    for(const Game& game : games)
    {
        DYNAMIC_SECTION(game.players << " players")
        {
            for(std::size_t i = 1; i < game.captures.size(); i++)
                REQUIRE(game.captures[i - 1].decisions < game.captures[i].decisions);

            MainWindow window;
            window.resize(1920, 1080);
            window.show();
            pump(200);

            QPushButton* newGame = window.findChild<QPushButton*>("newGame");
            REQUIRE(newGame != nullptr);

            const newgame::Config want = shotConfig(game.players);

            QTimer poll;
            DialogAnswer answer;

            answerModalStrictly<NewGameDialog>(poll, answer,
                                               [&want](NewGameDialog& dialog, DialogAnswer& found)
            { fillShotDialog(dialog, found, want); });
            newGame->click();
            poll.stop();

            {
                INFO("the setup dialog: "
                     << answer.problems.join(QStringLiteral("; ")).toStdString());
                REQUIRE(answer.found);
                REQUIRE(answer.problems.isEmpty());
            }

            TableScene* scene = window.findChild<TableScene*>();
            REQUIRE(scene != nullptr);

            // Each picture is a settled moment: with the cards' motion off, the frame the game
            // published is the frame shot, not a card half way to the felt.
            scene->setMotion(motion::Pace::Off);

            BidStripItem* bidStrip = scene->bidStripItem();
            REQUIRE(bidStrip != nullptr);

            HandItem* hand = scene->handItem();
            REQUIRE(hand != nullptr);

            std::size_t next = 0;

            for(int decision = 0;; decision++)
            {
                const bool asked = pumpUntil(20000, [&]
                { return bidStrip->isVisible() || firstPlayableSlot(*hand).has_value(); });

                // A target past the end of the game lands here, with the last
                // moment the table showed, rather than hanging.
                {
                    INFO("decision " << decision << ", " << describe(scene->lastSnapshot()));
                    REQUIRE(asked);
                }

                if(decision == game.captures[next].decisions)
                {
                    capture(window, *scene, game.captures[next], dir);

                    if(++next == game.captures.size())
                        break;
                }

                // One answer is one decision only if the prompt answered goes away before the next
                // is looked for: a strip that animated out, or a card the window refused, would
                // stay up to be counted twice, and every later picture would land early.
                bool taken = false;

                if(bidStrip->isVisible())
                {
                    REQUIRE(clickLowestBid(*bidStrip));
                    taken = pumpUntil(5000, [&] { return !bidStrip->isVisible(); });
                }
                else
                {
                    hand->activate(*firstPlayableSlot(*hand));
                    taken = pumpUntil(5000, [&] { return !firstPlayableSlot(*hand).has_value(); });
                }

                INFO("decision " << decision
                                 << " was not taken: " << describe(scene->lastSnapshot()));
                REQUIRE(taken);
            }

            REQUIRE(window.close());
        }
    }
}

// table-empty.png: the table alone in a bare view of 1920 x 1034, the mock-up's viewport less its
// 46-pixel menu bar, to set beside table-4-players.jpg below that bar. Inside the margins both
// leave 1888 x 1016, so the tables are drawn at one scale in one place and compare pixel for pixel.
TEST_CASE("A screenshot of the empty table at the mock-up's own scale", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    TableScene scene;
    scene.setTheme(Theme::dark());

    TableView view(&scene);
    view.resize(1920, 1034);
    view.show();
    pump(200);

    const QPixmap picture = view.grab();
    const QString path = QDir(dir).filePath(QStringLiteral("table-empty.png"));
    REQUIRE(picture.save(path));

    std::cout << path.toStdString() << ": the empty table\n";

    CHECK(picture.deviceIndependentSize().toSize() == QSize(1920, 1034));
}

// ---- the hand ----

// hand-1-card.png, hand-4-cards.png and hand-8-cards.png: a bare view at the mock-up's own scale,
// as table-empty.png is, to set beside the same-named pictures that capture_hands.py takes, which
// these follow card for card in its `SHOTS`.
namespace
{

struct HandShot
{
    const char* file;

    // 1-based, of 24: the round of a 4-player game that deals this many cards.
    unsigned int round;
    std::optional<romanian_whist::Card> trump;

    // In the order the hand shows them, which is the mock-up's: trump first, then
    // alternating colours, high to low. Those that may follow the King of Hearts are
    // lit, the rest dimmed.
    std::vector<romanian_whist::Card> hand;
    std::vector<bool> legal;

    // The card under the cursor, if any: the 8-card picture has the Queen of Hearts raised, as
    // though the cursor were on it.
    std::optional<std::size_t> raised;

    // Yours first, then clockwise.
    std::array<unsigned int, 4> bids;
};

std::vector<HandShot> handShots()
{
    using romanian_whist::Card;
    using romanian_whist::Rank;
    using romanian_whist::Suit;

    const Card sevenOfClubs(Rank::Seven, Suit::Clubs);

    return {
        { "hand-1-card.png",
          1,
          sevenOfClubs,
          { Card(Rank::Jack, Suit::Diamonds) },
          { true },
          std::nullopt,
          { 0, 1, 0, 0 } },
        { "hand-4-cards.png",
          7,
          sevenOfClubs,
          { Card(Rank::Nine, Suit::Clubs), Card(Rank::Ace, Suit::Spades),
            Card(Rank::Ten, Suit::Hearts), Card(Rank::Eight, Suit::Hearts) },
          { false, false, true, true },
          std::nullopt,
          { 1, 2, 0, 1 } },
        { "hand-8-cards.png",
          11,
          std::nullopt,
          { Card(Rank::Ace, Suit::Spades), Card(Rank::Jack, Suit::Spades),
            Card(Rank::Eight, Suit::Spades), Card(Rank::Queen, Suit::Hearts),
            Card(Rank::Nine, Suit::Hearts), Card(Rank::Seven, Suit::Hearts),
            Card(Rank::Ten, Suit::Clubs), Card(Rank::Queen, Suit::Diamonds) },
          { false, false, false, true, true, true, false, false },
          3,
          { 2, 3, 1, 1 } },
    };
}

// The moment the picture shows, as the snapshot the scene draws from: the mock-up's
// four names, nobody with a trick yet, every bid in, and seat 1's King on the felt.
GameSnapshot handMoment(const HandShot& shot)
{
    using romanian_whist::Card;
    using romanian_whist::Rank;
    using romanian_whist::Suit;

    const unsigned int cards = static_cast<unsigned int>(shot.hand.size());
    const char* const names[] = { "You", "Bogdan", "Ana", "Costel" };

    GameSnapshot snapshot;

    snapshot.humanSeat = 0;
    snapshot.activeSeat = 0;
    snapshot.roundNumber = shot.round;
    snapshot.roundCount = 24;
    snapshot.trickCount = cards;
    snapshot.trickNumber = 1;
    snapshot.phase = romanian_whist::GamePhase::Playing;
    snapshot.hasTrump = shot.trump.has_value();
    snapshot.trump = shot.trump.value_or(Card());
    snapshot.leadSeat = 1;
    snapshot.hasLeadSuit = true;
    snapshot.leadSuit = Suit::Hearts;
    snapshot.table = { PlayedCardView{ 1, Card(Rank::King, Suit::Hearts), true } };
    snapshot.seats.resize(4);

    for(unsigned int i = 0; i < 4; i++)
    {
        SeatView& seat = snapshot.seats[i];

        seat.seatIndex = i;
        seat.name = names[i];
        seat.isHuman = i == 0;

        // The mock-up's faces, which go with its names: You, Bogdan, Ana and Costel are the
        // catalogue's first four, so these pictures pair with its.
        seat.avatar = avatars::catalogue().at(i).id;
        seat.gender = avatars::catalogue().at(i).gender.value_or(Gender::Male);

        // Seat 1 bid first, as it leads. One-based, as the engine's getBiddingOrder() is: the
        // scoreboard lists the rows in this order, and a 0 there is "not known yet".
        seat.bidOrder = (i + 3) % 4 + 1;
        seat.hasBet = true;
        seat.bet = shot.bids[i];

        // Seat 1 has played its card.
        seat.cardsLeft = i == 1 ? cards - 1 : cards;

        snapshot.betSum += shot.bids[i];
    }

    snapshot.betsPlaced = 4;

    for(const Card& card : shot.hand)
        snapshot.hand.push_back(HandEntry{ card });

    return snapshot;
}

}

TEST_CASE("Screenshots of the hand at the mock-up's own scale", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    for(const HandShot& shot : handShots())
    {
        DYNAMIC_SECTION(shot.file)
        {
            TableScene scene;
            scene.setTheme(Theme::dark());
            scene.setSnapshot(std::make_shared<const GameSnapshot>(handMoment(shot)));

            // Your turn, as MainWindow hands it to the fan: the prompt's cards, with which of them
            // may be played.
            PlayPrompt prompt;
            prompt.promptId = 1;

            for(std::size_t i = 0; i < shot.hand.size(); i++)
            {
                prompt.entries.push_back(HandEntry{ shot.hand[i], shot.legal[i] });
                prompt.handIndex.push_back(i);
            }

            HandItem* hand = scene.handItem();
            hand->setPrompt(prompt);
            hand->setPlayable(true);

            // And to the trick panel, which says why the dimmed cards are out.
            scene.trickPanelItem()->setPrompt(prompt);

            TableView view(&scene);
            view.resize(1920, 1034);
            view.show();
            pump(200);

            // The cursor on the raised card, through the scene as a real one would arrive: on its
            // middle, which no other card and no panel covers.
            if(shot.raised)
            {
                const CardItem* raised = nullptr;

                for(QGraphicsItem* child : hand->childItems())
                {
                    const CardItem* card = dynamic_cast<const CardItem*>(child);

                    if(card && card->zValue() == static_cast<qreal>(*shot.raised))
                        raised = card;
                }

                REQUIRE(raised != nullptr);

                QGraphicsSceneHoverEvent hover(QEvent::GraphicsSceneHoverMove);
                hover.setScenePos(raised->scenePos());
                QCoreApplication::sendEvent(&scene, &hover);
                pump(100);

                CHECK(raised->isRaised());
            }

            const QPixmap picture = view.grab();
            const QString path = QDir(dir).filePath(QString::fromUtf8(shot.file));
            REQUIRE(picture.save(path));

            std::cout << path.toStdString() << ": your hand of " << shot.hand.size() << "\n";

            CHECK(picture.deviceIndependentSize().toSize() == QSize(1920, 1034));
            CHECK(hand->slotCount() == shot.hand.size());

            for(std::size_t i = 0; i < shot.hand.size(); i++)
                CHECK(hand->isPlayable(i) == shot.legal[i]);
        }
    }
}

// ---- the sheets ----

// sheet-pause.png, sheet-round.png, sheet-game-over.png, sheet-rules.png, sheet-settings.png,
// sheet-history.png and sheet-last-trick.png: each of the seven sheets over a table, at 1920 x
// 1034, the window less its menu bar. The mock-up has none, so these are looked at as they are.
namespace
{

const char* const sheetNames[] = { "Player", "Ana", "Bogdan", "Cristina", "Dan", "Elena" };

// A face of each player's own gender, as a dealt game gives them, except that Elena repeats Ana's,
// which a dealt game would not do while another woman's face is free.
const PlayerProfile sheetFaces[] = {
    { "", Gender::Male, "man-dark-hair-beard" }, { "", Gender::Female, "woman-long-brown-hair" },
    { "", Gender::Male, "man-hat-mustache" },    { "", Gender::Female, "woman-long-red-hair" },
    { "", Gender::Male, "man-white-hair-hat" },  { "", Gender::Female, "woman-long-brown-hair" }
};

// A fixture table, not a game: a round sheet that waits and a game's end are a whole game away, and
// what is looked at is the sheet, not the moment.
GameSnapshot sheetTable()
{
    GameSnapshot snapshot = fullTable();

    for(std::size_t i = 0; i < snapshot.seats.size(); i++)
    {
        snapshot.seats[i].name = sheetNames[i];
        snapshot.seats[i].gender = sheetFaces[i].gender;
        snapshot.seats[i].avatar = sheetFaces[i].avatar;
    }

    return snapshot;
}

RoundResult sheetRound()
{
    RoundResult result;
    result.roundNumber = 10;
    result.roundCount = 32;
    result.trickCount = 5;
    result.roundType = romanian_whist::RoundType::Normal;
    result.hasTrump = true;
    result.trump = romanian_whist::Card(romanian_whist::Rank::King, romanian_whist::Suit::Hearts);
    result.nextRoundCountsForStreaks = true;

    const int bets[] = { 1, 2, 0, 1, 2, 0 };
    const int taken[] = { 1, 1, 0, 2, 1, 0 };
    const int totals[] = { 34, 41, 28, 19, 37, 30 };

    for(std::size_t i = 0; i < 6; i++)
    {
        RoundSeatResult seat;
        seat.name = sheetNames[i];
        seat.seatIndex = static_cast<unsigned int>(i);
        seat.isHuman = i == 0;
        seat.hasBet = true;
        seat.bet = static_cast<unsigned int>(bets[i]);
        seat.tricksWon = static_cast<unsigned int>(taken[i]);
        seat.roundScore = bets[i] == taken[i] ? 5 + bets[i] : -std::abs(bets[i] - taken[i]);
        seat.totalScore = totals[i];
        // One seat on a streak of four, so the round sheet's warning line shows.
        seat.winStreak = i == 2 ? 4 : 0;
        seat.lossStreak = i == 3 ? 2 : 0;
        result.seats.push_back(seat);
    }

    return result;
}

// Twelve rounds of the six-seat schedule: six of one card, then two to seven. You, Ana and Bogdan
// hit all five rounds of two to six cards, and the engine's ten for it lands in the round of six, a
// +16 or +17; one-card rounds count for no streak (RULES.md).
std::vector<RoundResult> sheetHistory()
{
    const unsigned int cards[] = { 1, 1, 1, 1, 1, 1, 2, 3, 4, 5, 6, 7 };

    // Per round, per seat: the bid and the tricks taken.
    const int bets[12][6] = { { 0, 1, 0, 0, 1, 0 }, { 1, 0, 0, 1, 0, 0 }, { 0, 0, 1, 0, 0, 1 },
                              { 1, 1, 0, 0, 0, 0 }, { 0, 0, 0, 1, 1, 0 }, { 0, 1, 1, 0, 0, 0 },
                              { 1, 1, 0, 0, 1, 0 }, { 0, 1, 1, 0, 1, 1 }, { 1, 2, 0, 1, 1, 0 },
                              { 1, 1, 2, 0, 2, 1 }, { 2, 2, 1, 1, 1, 0 }, { 2, 1, 2, 1, 2, 1 } };
    const int taken[12][6] = { { 0, 1, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 1 },
                               { 0, 1, 0, 0, 0, 0 }, { 0, 0, 0, 1, 0, 0 }, { 0, 1, 0, 0, 0, 0 },
                               { 1, 1, 0, 0, 0, 0 }, { 0, 1, 1, 0, 0, 1 }, { 1, 2, 0, 1, 0, 0 },
                               { 1, 1, 2, 0, 1, 0 }, { 2, 2, 1, 0, 1, 0 }, { 2, 1, 1, 1, 1, 1 } };

    std::vector<RoundResult> rounds;
    int totals[6] = {};
    int hits[6] = {};
    int misses[6] = {};

    for(unsigned int r = 0; r < 12; r++)
    {
        RoundResult round;
        round.roundNumber = r + 1;
        round.roundCount = 32;
        round.trickCount = cards[r];

        for(std::size_t i = 0; i < 6; i++)
        {
            const int bet = bets[r][i];
            const int won = taken[r][i];
            const bool exact = bet == won;

            int worth = exact ? 5 + bet : -std::abs(bet - won);

            // The engine's streaks: rounds of one card count for neither.
            if(cards[r] > 1)
            {
                hits[i] = exact ? hits[i] + 1 : 0;
                misses[i] = exact ? 0 : misses[i] + 1;

                if(hits[i] == 5)
                    worth += 10;

                if(misses[i] == 5)
                    worth -= 10;
            }

            RoundSeatResult seat;
            seat.name = sheetNames[i];
            seat.seatIndex = static_cast<unsigned int>(i);
            seat.isHuman = i == 0;
            seat.hasBet = true;
            seat.bet = static_cast<unsigned int>(bet);
            seat.tricksWon = static_cast<unsigned int>(won);
            seat.roundScore = worth;
            seat.totalScore = totals[i];
            round.seats.push_back(seat);

            totals[i] += worth;
        }

        rounds.push_back(round);
    }

    return rounds;
}

// A finished trick of Hearts led by Bogdan, which Dan took with the Ace from the middle of the row.
lasttrick::Trick sheetTrick()
{
    using romanian_whist::Card;
    using romanian_whist::Rank;
    using romanian_whist::Suit;

    lasttrick::Trick trick;
    trick.roundNumber = 10;
    trick.humanSeat = 0;

    const std::pair<unsigned int, Card> played[] = {
        { 2, Card(Rank::Nine, Suit::Hearts) }, { 3, Card(Rank::King, Suit::Hearts) },
        { 4, Card(Rank::Ace, Suit::Hearts) },  { 5, Card(Rank::Seven, Suit::Hearts) },
        { 0, Card(Rank::Ten, Suit::Hearts) },  { 1, Card(Rank::Queen, Suit::Spades) }
    };

    for(const auto& [seat, card] : played)
        trick.cards.push_back({ card, seat, QString::fromUtf8(sheetNames[seat]), seat == 4 });

    return trick;
}

}

// A trick you led: your card on the felt below the trump's tray, your rhombus beside it, and the
// two seats after you have followed. Costel is to play, so your fan is drawn and not playable.
TEST_CASE("A screenshot of a trick you led", "[.screenshot]")
{
    using romanian_whist::Card;
    using romanian_whist::Rank;
    using romanian_whist::Suit;

    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    const HandShot shot{ "trick-you-led.png",
                         7,
                         Card(Rank::Seven, Suit::Clubs),
                         { Card(Rank::Nine, Suit::Clubs), Card(Rank::Ace, Suit::Spades),
                           Card(Rank::Eight, Suit::Hearts) },
                         { false, false, false },
                         std::nullopt,
                         { 1, 2, 0, 1 } };

    GameSnapshot snapshot = handMoment(shot);

    snapshot.activeSeat = 3;
    snapshot.leadSeat = 0;
    snapshot.trickCount = 4;
    snapshot.table = { PlayedCardView{ 0, Card(Rank::Ten, Suit::Hearts) },
                       PlayedCardView{ 1, Card(Rank::King, Suit::Hearts), true },
                       PlayedCardView{ 2, Card(Rank::Nine, Suit::Hearts) } };

    for(unsigned int i = 0; i < 4; i++)
        snapshot.seats[i].cardsLeft = i == 3 ? 4 : 3;

    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(snapshot));

    TableView view(&scene);
    view.resize(1920, 1034);
    view.show();
    pump(200);

    const QPixmap picture = view.grab();
    const QString path = QDir(dir).filePath(QString::fromUtf8(shot.file));
    REQUIRE(picture.save(path));

    std::cout << path.toStdString() << ": a trick you led\n";

    CHECK(picture.deviceIndependentSize().toSize() == QSize(1920, 1034));
}

TEST_CASE("Screenshots of the sheets", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    // Declared before the page, so its card art is destroyed after the page and the last trick's
    // sheet, which draws from it.
    TableScene scene;
    scene.setTheme(Theme::dark());
    scene.setSnapshot(std::make_shared<const GameSnapshot>(sheetTable()));

    QWidget page;
    page.resize(1920, 1034);

    TableView view(&scene, &page);
    view.setGeometry(page.rect());

    PauseOverlay* pause = new PauseOverlay(&page);

    RoundSheet* round = new RoundSheet(&page);
    round->showResult(sheetRound());

    GameOverPanel* over = new GameOverPanel(&page);
    std::vector<romanian_whist::Standing> standings;
    // A tie for first, so two rows are starred.
    const int finals[] = { 63, 63, 51, 47, 40, 22 };
    const unsigned int places[] = { 1, 1, 3, 4, 5, 6 };
    const std::size_t order[] = { 1, 4, 0, 5, 2, 3 };

    for(std::size_t i = 0; i < 6; i++)
        standings.push_back({ romanian_whist::Seat{ static_cast<unsigned int>(order[i]) },
                              sheetNames[order[i]], finals[i], places[i] });

    over->showResult(standings, { standings[0], standings[1] });

    RulesSheet* rules = new RulesSheet(&page);
    rules->showRules(shotConfig(6));

    SettingsSheet* settings = new SettingsSheet(&page);
    settings->setValues(newgame::DefaultSpeed, true, motion::defaultPace);

    // The history sheet, over the game's first twelve rounds, and the last trick sheet, over a
    // trick won mid-row.
    HistorySheet* history = new HistorySheet(&page);
    std::vector<QString> names;

    for(const char* name : sheetNames)
        names.push_back(QString::fromUtf8(name));

    history->showHistory(sheetHistory(), names);

    LastTrickSheet* last = new LastTrickSheet(&page);
    last->setCards(&scene.cardRenderer());
    last->showTrick(sheetTrick(), 10);

    const std::vector<std::pair<const char*, Overlay*>> shots = {
        { "sheet-pause.png", pause },       { "sheet-round.png", round },
        { "sheet-game-over.png", over },    { "sheet-rules.png", rules },
        { "sheet-settings.png", settings }, { "sheet-history.png", history },
        { "sheet-last-trick.png", last }
    };

    for(const auto& [file, sheet] : shots)
        sheet->hide();

    page.show();
    pump(200);

    for(const auto& [file, sheet] : shots)
    {
        sheet->setTheme(Theme::dark());
        sheet->show();
        sheet->raise();
        pump(100);

        const QPixmap picture = page.grab();
        const QString path = QDir(dir).filePath(QString::fromUtf8(file));
        REQUIRE(picture.save(path));

        std::cout << path.toStdString() << '\n';

        CHECK(picture.deviceIndependentSize().toSize() == QSize(1920, 1034));

        sheet->hide();
    }
}

// menu.png: the page the client opens on, in the real window at 1920 x 1080 - the
// room, the logo plaque and its two buttons, under the menu bar. No namesake in the
// mock-up, which has no menu page.
TEST_CASE("A screenshot of the main menu page", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    MainWindow window;
    window.resize(1920, 1080);
    window.show();
    pump(200);

    const QPixmap picture = window.grab();
    const QString path = QDir(dir).filePath(QStringLiteral("menu.png"));
    REQUIRE(picture.save(path));

    std::cout << path.toStdString() << ": the main menu page\n";

    CHECK(picture.deviceIndependentSize().toSize() == QSize(1920, 1080));
}

// menu-file-open.png, menu-game-open.png and menu-view-open.png: the menu page at 1920 x 1080
// with each menu open. grab() leaves popups out, so the menu is drawn in where Qt put it. The
// offscreen screen is 800 x 800, and the menus open inside it, at the window's left.
TEST_CASE("Screenshots of the menu bar's menus", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    MainWindow window;
    window.resize(1920, 1080);
    window.show();
    pump(200);

    MenuBar* bar = window.findChild<MenuBar*>();
    REQUIRE(bar != nullptr);

    const std::pair<const char*, MenuBar::Menu> shots[] = {
        { "menu-file-open.png", MenuBar::Menu::File },
        { "menu-game-open.png", MenuBar::Menu::Game },
        { "menu-view-open.png", MenuBar::Menu::View }
    };

    for(const auto& [file, which] : shots)
    {
        bar->showMenu(which);
        pump(100);

        DropdownMenu* menu = bar->menu(which);
        REQUIRE(menu->isVisible());

        // The last row lit, as under the cursor, so a picture shows both looks.
        menu->setActiveAction(menu->actions().isEmpty() ? nullptr : menu->actions().last());
        pump(50);

        QPixmap picture = window.grab();
        const QPixmap dropdown = menu->grab();

        {
            QPainter painter(&picture);
            painter.drawPixmap(window.mapFromGlobal(menu->pos()), dropdown);
        }

        // A picture of where the panel was asked for and not where it went would hide a
        // panel that slid off its button.
        const QRect panel = menu->panelRect().translated(menu->pos());
        CHECK(panel.left() == bar->button(which)->mapToGlobal(QPoint(0, 0)).x());
        CHECK(QRect(window.mapToGlobal(QPoint(0, 0)), window.size()).contains(panel));

        const QString path = QDir(dir).filePath(QString::fromUtf8(file));
        REQUIRE(picture.save(path));

        std::cout << path.toStdString() << ": the menu page with a menu open\n";

        menu->hide();
        pump(50);

        CHECK(picture.deviceIndependentSize().toSize() == QSize(1920, 1080));
    }
}

// ---- the language dialog ----

// language.png: the dialog that asks for the language before the window is built, at its own size.
// Romanian is lit to start only in an active window, and the offscreen platform never activates
// one, so it is not lit here.
TEST_CASE("A screenshot of the language dialog", "[.screenshot]")
{
    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    LanguageDialog dialog;
    dialog.show();
    pump(200);

    const QPixmap picture = dialog.grab();
    const QString path = QDir(dir).filePath(QStringLiteral("language.png"));
    REQUIRE(picture.save(path));

    std::cout << path.toStdString() << ": the language dialog\n";

    CHECK(picture.deviceIndependentSize().toSize() == dialog.size());
}

// new-game-small.png, new-game-more.png and new-game.png: the setup dialog at its own size on
// shotConfig(4), as it first opens, with More options open, and with Technical options open too.
// No namesake in the mock-up.
TEST_CASE("Screenshots of the new game dialog", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    struct Shot
    {
        const char* file;
        bool more;
        bool technical;
        qreal scale = 1.0;
    };

    // As it opens on a 1920 x 1080 screen, less a desktop's top bar.
    const qreal large = newgame::scaleFor(1080 - 32);

    for(const Shot& shot :
        { Shot{ "new-game-small.png", false, false }, Shot{ "new-game-more.png", true, false },
          Shot{ "new-game.png", true, true },
          Shot{ "new-game-large-small.png", false, false, large },
          Shot{ "new-game-large.png", true, true, large } })
    {
        newgame::Config config = shotConfig(4);
        config.moreOptions = shot.more;
        config.technicalOptions = shot.technical;

        // As a new player finds it, where the games shot elsewhere wait for nobody.
        config.waitAfterEachRound = newgame::Config{}.waitAfterEachRound;

        // A fixed deal opens Technical options by itself.
        if(!shot.technical)
            config.shuffleSeed.reset();

        NewGameDialog dialog(config, nullptr, Theme::dark(), shot.scale);

        // The dialog draws fresh names as it opens: the config's are typed back in, so
        // the picture is the same on every run.
        for(std::size_t seat = 0; seat < config.bots.size(); seat++)
        {
            QLineEdit* name = dialog.findChild<QLineEdit*>(QStringLiteral("botName%1").arg(seat));
            REQUIRE(name != nullptr);
            name->setText(QString::fromStdString(config.bots.at(seat).name));
        }

        dialog.show();
        pump(200);

        const QPixmap picture = dialog.grab();
        const QString path = QDir(dir).filePath(QString::fromLatin1(shot.file));
        REQUIRE(picture.save(path));

        std::cout << path.toStdString() << ": the new game dialog\n";

        CHECK(picture.deviceIndependentSize().toSize() == dialog.size());
    }
}

// ---- the window's sizes ----

// window-Np-WxH.png: a game of N at your turn to play, in a bare view the size of a window's table
// (W x H), from a large screen down to the least window. forehead-notice-Np-WxH.png: a Forehead
// round's first frame with its notice up, and forehead-pointed-6p-WxH.png one player's rack pointed at.
namespace
{

const char* const windowNames[] = { "Player", "Ana", "Bogdan", "Cristina", "Dan", "Elena" };

// The table less its menu bar: a 2560 x 1440 screen and a 1920 x 1080 one, full; 1536 x 864 and
// 1366 x 768 maximized; and the least window.
const std::pair<const char*, QSize> windowSizes[] = {
    { "2560x1394", QSize(2560, 1394) }, { "1920x1034", QSize(1920, 1034) },
    { "1536x739", QSize(1536, 739) },   { "1366x643", QSize(1366, 643) },
    { "1366x640", QSize(1366, 640) },
};

// Round 12, your turn in the first trick, the two seats before you down.
GameSnapshot windowTable(unsigned int seats)
{
    using romanian_whist::Card;
    using romanian_whist::Rank;
    using romanian_whist::Suit;

    GameSnapshot s = fullTable();
    s.seats.resize(seats);

    s.roundNumber = 12;
    s.roundCount = seats == 6 ? 32 : 24;
    s.trickCount = 7;
    s.trickNumber = 1;
    s.hasTrump = true;
    s.trump = Card(Rank::Queen, Suit::Hearts);
    s.leadSeat = seats - 2;
    s.activeSeat = 0;
    s.hasLeadSuit = true;
    s.leadSuit = Suit::Clubs;
    s.table = { PlayedCardView{ seats - 2, Card(Rank::Nine, Suit::Clubs), false },
                PlayedCardView{ seats - 1, Card(Rank::King, Suit::Clubs), true } };
    s.hand = { HandEntry{ Card(Rank::Seven, Suit::Clubs) },
               HandEntry{ Card(Rank::Ace, Suit::Clubs) },
               HandEntry{ Card(Rank::Nine, Suit::Diamonds) },
               HandEntry{ Card(Rank::Queen, Suit::Diamonds) },
               HandEntry{ Card(Rank::Ten, Suit::Hearts) },
               HandEntry{ Card(Rank::King, Suit::Hearts) },
               HandEntry{ Card(Rank::Jack, Suit::Spades) } };

    const unsigned int bets[] = { 2, 1, 0, 3, 1, 0 };
    const int totals[] = { 18, 33, 20, 47, 45, 41 };
    const unsigned int wins[] = { 0, 2, 0, 3, 3, 1 };
    const unsigned int losses[] = { 2, 0, 1, 0, 0, 0 };

    s.betSum = 0;
    s.betsPlaced = seats;

    for(unsigned int i = 0; i < seats; i++)
    {
        SeatView& seat = s.seats[i];

        seat.name = windowNames[i];
        seat.hasBet = true;
        seat.bet = bets[i];
        seat.tricksWon = 0;
        seat.totalScore = totals[i];
        seat.winStreak = wins[i];
        seat.lossStreak = losses[i];
        seat.bidOrder = (i + 2) % seats + 1;
        seat.cardsLeft = i >= seats - 2 ? 6 : 7;
        s.betSum += bets[i];
    }

    return s;
}

// The same players at the start of a Forehead round, you to bid first: every other player's one
// card in view, yours not.
GameSnapshot foreheadWindowTable(unsigned int seats)
{
    using romanian_whist::Card;
    using romanian_whist::Rank;
    using romanian_whist::Suit;

    const Card cards[] = { Card(Rank::Ace, Suit::Spades),    Card(Rank::Ten, Suit::Hearts),
                           Card(Rank::King, Suit::Diamonds), Card(Rank::Nine, Suit::Clubs),
                           Card(Rank::Jack, Suit::Hearts),   Card(Rank::Queen, Suit::Spades) };

    GameSnapshot s = windowTable(seats);
    s.roundType = romanian_whist::RoundType::Forehead;
    s.roundNumber = s.roundCount - 1;
    s.phase = romanian_whist::GamePhase::Betting;
    s.trickCount = 1;
    s.trickNumber = 0;
    s.hasLeadSuit = false;
    s.table.clear();
    s.hand.clear();
    s.betsPlaced = 0;
    s.betSum = 0;

    for(unsigned int i = 0; i < seats; i++)
    {
        SeatView& seat = s.seats[i];

        seat.hasBet = false;
        seat.cardsLeft = 1;
        seat.hand.clear();

        if(i != 0)
            seat.hand = { HandEntry{ cards[i] } };
    }

    return s;
}

// The view at `size` and settled, as a window is once its resize ends.
QPixmap grabAt(TableView& view, QSize size)
{
    view.resize(size);
    pump(100);
    view.finishResize();
    pump(100);

    return view.grab();
}

void saveShot(const QPixmap& picture, const QString& dir, const QString& file, QSize size)
{
    const QString path = QDir(dir).filePath(file);
    REQUIRE(picture.save(path));

    std::cout << path.toStdString() << "\n";

    CHECK(picture.deviceIndependentSize().toSize() == size);
}

}

TEST_CASE("Screenshots of the table from a large screen to the least window", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    for(unsigned int seats : { 4u, 5u, 6u })
    {
        const GameSnapshot snapshot = windowTable(seats);

        TableScene scene;
        scene.setTheme(Theme::dark());
        scene.setSnapshot(std::make_shared<const GameSnapshot>(snapshot));

        // Your turn: the two clubs may follow, the rest are dimmed.
        PlayPrompt prompt;
        prompt.promptId = 1;

        for(std::size_t i = 0; i < snapshot.hand.size(); i++)
        {
            prompt.entries.push_back(HandEntry{ snapshot.hand[i].card, i < 2 });
            prompt.handIndex.push_back(i);
        }

        scene.handItem()->setPrompt(prompt);
        scene.handItem()->setPlayable(true);
        scene.trickPanelItem()->setPrompt(prompt);

        TableView view(&scene);
        view.show();

        for(const auto& [name, size] : windowSizes)
        {
            saveShot(grabAt(view, size), dir,
                     QStringLiteral("window-%1p-%2.png").arg(seats).arg(QString::fromUtf8(name)),
                     size);
        }
    }
}

TEST_CASE("Screenshots of a Forehead round's notice and a pointed card", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    const std::pair<const char*, QSize> sizes[] = { windowSizes[1], windowSizes[3] };

    for(unsigned int seats : { 4u, 6u })
    {
        TableScene scene;
        scene.setTheme(Theme::dark());
        scene.setSnapshot(std::make_shared<const GameSnapshot>(foreheadWindowTable(seats)));

        TableView view(&scene);
        view.show();

        scene.showForeheadNotice(true);

        for(const auto& [name, size] : sizes)
        {
            saveShot(grabAt(view, size), dir,
                     QStringLiteral("forehead-notice-%1p-%2.png")
                         .arg(seats)
                         .arg(QString::fromUtf8(name)),
                     size);
        }

        if(seats != 6)
            continue;

        // Bogdan's rack pointed at, after the notice, with your bid asked: his card over his
        // portrait.
        scene.showForeheadNotice(false);

        BetPrompt bid;
        bid.promptId = 1;
        bid.handSize = 1;
        bid.roundType = romanian_whist::RoundType::Forehead;
        scene.bidStripItem()->setPrompt(bid);

        const romanian_whist::Card bogdans = scene.lastSnapshot()->seats[2].hand.front().card;

        for(const auto& [name, size] : sizes)
        {
            static_cast<void>(grabAt(view, size));

            std::optional<QPointF> over;

            for(QGraphicsItem* item : scene.items())
            {
                const auto* rack = dynamic_cast<const RackItem*>(item);

                if(!rack || !rack->isVisible() || rack->shown().faces.empty()
                   || rack->shown().faces.front() != bogdans)
                    continue;

                // A point on the card with nothing over it: the rack's foot is under the player's
                // card.
                const QRectF box = rack->shape().boundingRect();

                for(int step = 1; step < 10 && !over; step++)
                {
                    const QPointF at = rack->mapToScene(
                        QPointF(box.center().x(), box.top() + box.height() * step / 10.0));
                    const QList<QGraphicsItem*> under = scene.items(at, Qt::IntersectsItemShape,
                                                                    Qt::DescendingOrder);

                    if(!under.isEmpty() && under.front() == rack)
                        over = at;
                }
            }

            REQUIRE(over.has_value());

            QGraphicsSceneHoverEvent hover(QEvent::GraphicsSceneHoverMove);
            hover.setScenePos(*over);
            QCoreApplication::sendEvent(&scene, &hover);
            pump(100);

            saveShot(view.grab(), dir,
                     QStringLiteral("forehead-pointed-6p-%1.png").arg(QString::fromUtf8(name)),
                     size);
        }
    }
}

// drag-Np-NN.png: a window dragged by its corner from 1920 x 1034 down to the least, a frame at
// each step as the screen would show it mid-drag, and a last frame once the corner is let go.
TEST_CASE("Frames of a window dragged from full screen to the least", "[.screenshot]")
{
    const ShotsTranslation translation;

    const QString dir = shotsDirectory();
    REQUIRE(QDir().mkpath(dir));

    const QSize from(1920, 1034);
    const QSize to(1366, 640);
    constexpr int frames = 36;

    for(unsigned int seats : { 4u, 6u })
    {
        TableScene scene;
        scene.setTheme(Theme::dark());
        scene.setSnapshot(std::make_shared<const GameSnapshot>(windowTable(seats)));

        TableView view(&scene);
        view.resize(from);
        view.show();
        pump(200);
        static_cast<void>(view.grab());

        for(int frame = 0; frame <= frames + 1; frame++)
        {
            const qreal f = static_cast<qreal>(std::min(frame, frames)) / frames;
            const QSize size(qRound(from.width() + f * (to.width() - from.width())),
                             qRound(from.height() + f * (to.height() - from.height())));

            // The last frame is the corner let go.
            if(frame <= frames)
                view.resize(size);
            else
                view.finishResize();

            QCoreApplication::processEvents();

            const QString file =
                QStringLiteral("drag-%1p-%2.png").arg(seats).arg(frame, 2, 10, QLatin1Char('0'));
            REQUIRE(view.grab().save(QDir(dir).filePath(file)));
        }

        std::cout << dir.toStdString() << "/drag-" << seats << "p-*.png\n";
    }
}
