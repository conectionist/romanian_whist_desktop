#include <catch2/catch_test_macros.hpp>

#include "LessonDriving.h"
#include "MainWindow.h"
#include "RomanianTranslation.h"
#include "ShotDriving.h"
#include "WindowDriving.h"
#include "core/GameSnapshot.h"
#include "engine/Prompts.h"
#include "paint/Theme.h"
#include "table/BidBubbleItem.h"
#include "table/BidStripItem.h"
#include "table/ForeheadNoticeItem.h"
#include "table/HandItem.h"
#include "table/Motion.h"
#include "table/TableScene.h"
#include "table/TableView.h"
#include "ui/GameOverPanel.h"
#include "ui/HistorySheet.h"
#include "ui/NewGameDialog.h"
#include "ui/RoundSheet.h"
#include "ui/RulesSheet.h"
#include "ui/SettingsSheet.h"

#include <romanian_whist/BetContext.h>
#include <romanian_whist/Card.h>
#include <romanian_whist/PlayContext.h>
#include <romanian_whist/Scoreboard.h>
#include <romanian_whist/strategies/LowRiskStrategy.h>

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGraphicsScene>
#include <QGraphicsSceneEvent>
#include <QGraphicsSceneMouseEvent>
#include <QImage>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPixmap>
#include <QPointF>
#include <QPushButton>
#include <QSize>
#include <QSlider>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QTimer>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The pictures in docs/readme/, made off screen from real games, so that one command makes them
// again after any change to the client (tools/readme_pictures.py). A tool, not a test: its tags
// are hidden, so a bare run and ctest skip it, as ScreenshotTool.cpp's are.
namespace
{
using driving::answerModalStrictly;
using driving::clickBid;
using driving::clickCorner;
using driving::DialogAnswer;
using driving::pump;
using driving::pumpUntil;
using driving::requireChild;
using shots::describe;
using shots::fillShotDialog;
using shots::firstPlayableSlot;
using shots::holdTimerAt;

// Where the pictures go: `WHIST_README_DIR`, or shots/readme under the current directory, which
// .gitignore keeps out of a commit. The Romanian ones go under ro/ and the recordings' frames
// under frames/.
QString outputDirectory()
{
    return qEnvironmentVariableIsEmpty("WHIST_README_DIR")
             ? QStringLiteral("shots/readme")
             : qEnvironmentVariable("WHIST_README_DIR");
}

// Where a recording's frames go, under frames/.
QString framesDirectory(const char* recording)
{
    return QDir(outputDirectory())
        .filePath(QStringLiteral("frames/") + QString::fromUtf8(recording));
}

// ---- the games ----

// Four games are dealt through the setup dialog, each from a fixed seed against opponents that
// play the same way every time, so a game repeats. The seeds and the decision counts below were
// picked from runs of the survey at the end of this file.
struct Setup
{
    // Seats besides yours; the whole table in a watched game.
    unsigned int bots;
    bool watching;
    romanian_whist::GameStructure structure;
    bool allOnesForehead;
    bool wait;
    int speed;
    std::uint32_t seed;
};

// You and three: bidding and a hand to choose from.
constexpr Setup biddingGame{
    .bots = 3,
    .watching = false,
    .structure = romanian_whist::GameStructure::S_818,
    .allOnesForehead = false,
    .wait = false,
    .speed = newgame::FastestSpeed,
    .seed = 42u,
};

// You and five, with every one-card round Forehead: the notice and the largest table.
constexpr Setup sixSeatGame{
    .bots = 5,
    .watching = false,
    .structure = romanian_whist::GameStructure::S_181,
    .allOnesForehead = true,
    .wait = false,
    .speed = newgame::FastestSpeed,
    .seed = 42u,
};

// You and three at the dialog's own settings, waiting after every round: the history, the round
// results, the final results and the first recording.
constexpr Setup historyGame{
    .bots = 3,
    .watching = false,
    .structure = romanian_whist::GameStructure::S_181,
    .allOnesForehead = false,
    .wait = true,
    .speed = newgame::FastestSpeed,
    .seed = 12u,
};

// Six computers, a notch slower than the default so a watcher can follow.
constexpr Setup watchingGame{
    .bots = 6,
    .watching = true,
    .structure = romanian_whist::GameStructure::S_818,
    .allOnesForehead = false,
    .wait = true,
    .speed = 1,
    .seed = 42u,
};

// Your decisions made before round 8's bid: a bid and a card each in the four one-card rounds, then
// rounds of two, three and four cards.
constexpr int recordedFrom = 20;

// The opponents in the order the dialog's rows list them, a level each: the Cyborg has its own
// stock name there.
newgame::Config configFor(const Setup& setup)
{
    struct Opponent
    {
        const char* name;
        Gender gender;
        newgame::BotLevel level;
    };

    static const std::array<Opponent, 6> opponents = {
        Opponent{ "Ana", Gender::Female, newgame::BotLevel::LowRisk },
        Opponent{ "Cyborg", Gender::Male, newgame::BotLevel::Cyborg },
        Opponent{ "Cristina", Gender::Female, newgame::BotLevel::Ducking },
        Opponent{ "Dan", Gender::Male, newgame::BotLevel::LowRisk },
        Opponent{ "Elena", Gender::Female, newgame::BotLevel::Cyborg },
        Opponent{ "Bogdan", Gender::Male, newgame::BotLevel::Ducking },
    };

    // The dialog's own defaults, so the human's name is the one in the language installed.
    newgame::Config config = newgame::defaults();
    config.spectator = setup.watching;
    config.bots.clear();
    config.botLevels.clear();

    for(unsigned int i = 0; i < setup.bots; i++)
    {
        config.bots.push_back(PlayerProfile{ opponents.at(i).name, opponents.at(i).gender });
        config.botLevels.push_back(opponents.at(i).level);
    }

    config.structure = setup.structure;
    config.endWithForeheadAndHidden = true;
    config.all1GamesAreForehead = setup.allOnesForehead;
    config.shuffleSeed = setup.seed;
    config.botSpeed = setup.speed;
    config.waitAfterEachRound = setup.wait;

    return config;
}

// Deals `config` through the real dialog, control by control, as ScreenshotTool.cpp does.
void deal(MainWindow& window, const newgame::Config& config)
{
    QPushButton* newGame = requireChild<QPushButton>(window, "newGame");

    QTimer poll;
    DialogAnswer answer;

    answerModalStrictly<NewGameDialog>(poll, answer,
                                       [&config](NewGameDialog& dialog, DialogAnswer& found)
    { fillShotDialog(dialog, found, config); });
    newGame->click();
    poll.stop();

    INFO("the setup dialog: " << answer.problems.join(QStringLiteral("; ")).toStdString());
    REQUIRE(answer.found);
    REQUIRE(answer.problems.isEmpty());
}

// What the game is waiting for, in the order the loop looks: a finished game, a Forehead round's
// notice, a round sheet that holds the game, your bid, your card.
enum class Stop
{
    Nothing,
    GameOver,
    Notice,
    RoundSheet,
    Bid,
    Card
};

const char* nameOf(Stop stop)
{
    switch(stop)
    {
    case Stop::Nothing:    return "nothing";
    case Stop::GameOver:   return "the game over panel";
    case Stop::Notice:     return "the Forehead notice";
    case Stop::RoundSheet: return "the round sheet";
    case Stop::Bid:        return "your bid";
    case Stop::Card:       return "your card";
    }

    return "?";
}

void clickAt(QGraphicsScene& scene, QPointF at)
{
    QGraphicsSceneMouseEvent down(QEvent::GraphicsSceneMousePress);
    down.setScenePos(at);
    down.setButton(Qt::LeftButton);
    down.setButtons(Qt::LeftButton);
    QCoreApplication::sendEvent(&scene, &down);

    QGraphicsSceneMouseEvent up(QEvent::GraphicsSceneMouseRelease);
    up.setScenePos(at);
    up.setButton(Qt::LeftButton);
    QCoreApplication::sendEvent(&scene, &up);
}

// A game in a real window, played for you by the engine's own low-risk strategy: it bids what its
// hand takes and then plays to that bid, so the scores read like a real game and not like a row of
// zeros. It reads the table off the scene's last frame, as a player reads it off the screen.
class Play
{
public:
    Play(MainWindow& mainWindow, bool waitsAtRounds)
        : window(mainWindow),
          waits(waitsAtRounds),
          scene(requireChild<TableScene>(mainWindow)),
          view(requireChild<TableView>(mainWindow)),
          strip(scene->bidStripItem()),
          hand(scene->handItem()),
          notice(scene->foreheadNotice()),
          roundSheet(requireChild<RoundSheet>(mainWindow)),
          gameOver(requireChild<GameOverPanel>(mainWindow))
    {
    }

    // Runs the game until it asks for something, or fails the case after `limitMs` naming the
    // last frame, so a game that stalls is a message and not a hang.
    Stop wait(int limitMs = 30000)
    {
        Stop found = Stop::Nothing;

        const bool asked = pumpUntil(limitMs, [this, &found]
        {
            found = stopNow();
            return found != Stop::Nothing;
        });

        INFO("after " << decisions << " decisions, " << describe(scene->lastSnapshot()));
        REQUIRE(asked);

        return found;
    }

    // Answers what wait() found, as the scripted player. `showing` is for a recording: it thinks
    // for a moment and points at its choice before making it, as a person does.
    std::string answer(Stop stop, bool showing = false)
    {
        switch(stop)
        {
        case Stop::Notice:
        {
            clickAt(*scene, notice->mapToScene(notice->okRect().center()));
            REQUIRE(pumpUntil(5000, [this] { return !notice->isVisible(); }));
            return "OK";
        }

        case Stop::RoundSheet:
        {
            requireChild<QPushButton>(*roundSheet, "continueRound")->click();
            REQUIRE(pumpUntil(5000, [this] { return !roundSheet->isVisible(); }));
            return "Continue";
        }

        case Stop::Bid:
        {
            const unsigned int bet = chooseBid();

            if(showing)
            {
                pointAt(bidPoint(bet));
                CHECK(strip->hoveredBid() == std::optional<unsigned int>(bet));
            }

            REQUIRE(clickBid(*strip, bet));

            if(showing)
                pointAway();

            INFO("the bid of " << bet << " was not taken: " << describe(scene->lastSnapshot()));
            REQUIRE(pumpUntil(5000, [this] { return !strip->isVisible(); }));
            decisions++;

            return "bid " + std::to_string(bet);
        }

        case Stop::Card:
        {
            const std::size_t slot = chooseSlot();

            if(showing)
                pointAt(cardPoint(slot));

            // One answer is one decision only if the prompt answered goes away before the next
            // is looked for.
            hand->activate(slot);

            if(showing)
                pointAway();

            INFO("the card in slot " << slot
                                     << " was not taken: " << describe(scene->lastSnapshot()));
            REQUIRE(pumpUntil(5000, [this] { return !firstPlayableSlot(*hand).has_value(); }));
            decisions++;

            return "slot " + std::to_string(slot);
        }

        case Stop::GameOver:
        case Stop::Nothing:  break;
        }

        FAIL("nothing to answer at " << nameOf(stop));
        return {};
    }

    // How many of your cards a click would play now.
    std::size_t playable() const
    {
        std::size_t count = 0;

        for(std::size_t slot = 0; slot < hand->slotCount(); slot++)
            count += hand->isPlayable(slot) ? 1 : 0;

        return count;
    }

    // The moment as words, with what each kind of stop adds, for the survey and for a failure.
    std::string where(Stop stop) const
    {
        const std::shared_ptr<const GameSnapshot> s = scene->lastSnapshot();
        std::string text = std::string(nameOf(stop)) + ": " + describe(s);

        if(!s)
            return text;

        if(stop == Stop::Bid)
        {
            text += "; bids 0 to " + std::to_string(strip->fields().highest);

            if(strip->fields().forbidden)
                text += ", not " + std::to_string(*strip->fields().forbidden);

            text += "; " + std::to_string(s->betsPlaced) + " bids made";
        }

        if(stop == Stop::Card)
        {
            text += "; " + std::to_string(playable()) + " of " + std::to_string(hand->slotCount())
                  + " playable";
        }

        if(stop == Stop::RoundSheet || stop == Stop::GameOver)
        {
            text += "; totals";

            for(const SeatView& seat : s->seats)
                text += " " + seat.name + " " + std::to_string(seat.totalScore);
        }

        return text;
    }

    // The game's pace, from the Settings sheet as a player sets it: the game in play takes it
    // at once, and the table's cards move again at the window's own pace.
    void setSpeed(int speed)
    {
        requireChild<QAction>(window, "settingsAction")->trigger();

        SettingsSheet* settings = requireChild<SettingsSheet>(window);
        REQUIRE(settings->isVisible());

        requireChild<QSlider>(*settings, "settingsSpeed")->setValue(speed);
        requireChild<QPushButton>(*settings, "settingsDone")->click();
        pump(200);

        REQUIRE_FALSE(settings->isVisible());
    }

    // The engine is parked on the prompt, so nothing moves while the last frame settles. No bid
    // bubbles either: they are a few milliseconds old and still being said at the bots' top
    // speed, and a picture shows the table between bids.
    void settle()
    {
        pump(200);
        dismissBubbles();
    }

    void dismissBubbles() const
    {
        const std::shared_ptr<const GameSnapshot> s = scene->lastSnapshot();

        if(!s)
            return;

        for(std::size_t seat = 0; seat < s->seats.size(); seat++)
        {
            if(BidBubbleItem* bubble = scene->bidBubble(seat))
                bubble->dismiss();
        }
    }

    // The cursor over a spot of the table, after a moment's thought: a move on the view's
    // viewport, as a player's mouse makes, which the view hands to the scene.
    void pointAt(QPointF at)
    {
        pump(900);

        const QPoint local = view->mapFromScene(at);
        QMouseEvent move(QEvent::MouseMove, QPointF(local),
                         QPointF(view->viewport()->mapToGlobal(local)), Qt::NoButton, Qt::NoButton,
                         Qt::NoModifier);
        QCoreApplication::sendEvent(view->viewport(), &move);
        pump(700);
    }

    // And off it. The leave names the view's viewport, which the scene reads the view through: a
    // leave naming no widget crashes it.
    void pointAway()
    {
        QGraphicsSceneEvent leave(QEvent::GraphicsSceneLeave);
        leave.setWidget(view->viewport());
        QCoreApplication::sendEvent(scene, &leave);
    }

    MainWindow& window;
    bool waits;
    TableScene* scene;
    TableView* view;
    BidStripItem* strip;
    HandItem* hand;
    ForeheadNoticeItem* notice;
    RoundSheet* roundSheet;
    GameOverPanel* gameOver;

    // How many bids and cards the scripted player has made.
    int decisions = 0;

private:
    [[nodiscard]] Stop stopNow() const
    {
        if(gameOver->isVisible())
            return Stop::GameOver;

        if(notice->isVisible())
            return Stop::Notice;

        if(waits && roundSheet->isVisible())
            return Stop::RoundSheet;

        if(strip->isVisible())
            return Stop::Bid;

        if(firstPlayableSlot(*hand).has_value())
            return Stop::Card;

        return Stop::Nothing;
    }

    [[nodiscard]] QPointF bidPoint(unsigned int bet) const
    {
        return strip->mapToScene(strip->buttonRect(bet).center());
    }

    [[nodiscard]] QPointF cardPoint(std::size_t slot) const
    {
        const std::shared_ptr<const GameSnapshot> s = scene->lastSnapshot();

        // A blind round's cards are backs, which rest where the middle one does.
        const romanian_whist::Card card = slot < s->hand.size() ? s->hand[slot].card
                                                                : romanian_whist::Card{};
        const std::optional<tablespace::Placement> resting = hand->restingPlacement(card);

        REQUIRE(resting.has_value());

        return hand->mapToScene(resting->centre);
    }

    // The strategy's bid, or the lowest the strip offers when it names one that is barred. A
    // Forehead or Hidden round shows no hand, and the strategy bids nothing on an empty one.
    [[nodiscard]] unsigned int chooseBid()
    {
        const std::shared_ptr<const GameSnapshot> s = scene->lastSnapshot();
        const bidstrip::Fields& fields = strip->fields();

        std::vector<romanian_whist::Card> cards;

        for(const HandEntry& entry : s->hand)
            cards.push_back(entry.card);

        romanian_whist::BetContext context{ cards };

        if(s->hasTrump)
            context.trump = s->trump;

        context.isFirstPlayer = s->betsPlaced == 0;
        context.forbiddenBet = fields.forbidden;
        context.roundType = s->roundType;

        const unsigned int wanted = strategy.getBestBet(context);

        if(bidstrip::offers(fields, wanted))
            return wanted;

        for(unsigned int bet = 0; bet <= fields.highest; bet++)
        {
            if(bidstrip::offers(fields, bet))
                return bet;
        }

        FAIL("the strip offers no bid: " << describe(s));
        return 0;
    }

    // The strategy's card, as its slot in the fan; the first card that may be played when the
    // hand is not shown or the strategy's choice cannot be played.
    [[nodiscard]] std::size_t chooseSlot()
    {
        const std::shared_ptr<const GameSnapshot> s = scene->lastSnapshot();
        const std::optional<std::size_t> first = firstPlayableSlot(*hand);

        REQUIRE(first.has_value());

        if(s->hand.empty() || s->hand.size() != hand->slotCount() || s->humanSeat < 0)
            return *first;

        std::vector<romanian_whist::Card> cards;
        std::vector<romanian_whist::Card> played;

        for(const HandEntry& entry : s->hand)
            cards.push_back(entry.card);

        for(const PlayedCardView& shown : s->table)
            played.push_back(shown.card);

        const SeatView& me = s->seats.at(static_cast<std::size_t>(s->humanSeat));

        romanian_whist::PlayContext context{ cards, played };

        if(s->hasTrump)
            context.trump = s->trump;

        if(s->hasLeadSuit && !s->table.empty())
            context.leadSuit = s->leadSuit;

        context.bet = me.bet;
        context.tricksWon = me.tricksWon;

        const std::optional<romanian_whist::Card> choice = strategy.getBestChoice(context);

        if(!choice)
            return *first;

        const auto at = std::find(cards.begin(), cards.end(), *choice);

        if(at == cards.end())
            return *first;

        const std::size_t slot = static_cast<std::size_t>(at - cards.begin());

        return hand->isPlayable(slot) ? slot : *first;
    }

    // Stateless, so one is enough for every decision of the game.
    romanian_whist::LowRiskStrategy strategy;
};

// What a picture is expected to show, read back off the scene's last frame: a count of decisions
// is only as good as the engine prompting the way it did when it was counted, so every picture
// states its moment and fails when the game has moved.
struct Moment
{
    unsigned int round;  // 1-based
    unsigned int trick;  // 1-based; 0 while the round is still bidding
    std::size_t onTable; // cards already played to this trick
    std::size_t inHand;  // the human's
};

// What the caption in README.md says of a turn to play: the suit to follow, and how many of
// your cards may. A deal that moves could keep its moment and lose these, so they are checked.
struct Follow
{
    romanian_whist::Suit suit;
    std::size_t playable;
};

// A sheet opened over the table for the picture, and closed again after it.
enum class Sheet
{
    None,
    Rules,
    History
};

struct Shot
{
    const char* file;
    Stop stop;

    // How many bids and cards the scripted player has made when the picture is taken: 0 is the
    // first bid of round 1.
    int decisions;

    Moment moment;
    Sheet sheet = Sheet::None;
    std::optional<Follow> follow = std::nullopt;
};

void openSheet(Play& play, Sheet sheet)
{
    if(sheet == Sheet::Rules)
    {
        requireChild<QAction>(play.window, "rulesAction")->trigger();
        REQUIRE(requireChild<RulesSheet>(play.window)->isVisible());
    }
    else if(sheet == Sheet::History)
    {
        clickCorner(play.scene->historyButton());
        REQUIRE(requireChild<HistorySheet>(play.window)->isVisible());
    }
}

void closeSheet(Play& play, Sheet sheet)
{
    if(sheet == Sheet::Rules)
        requireChild<QPushButton>(play.window, "rulesClose")->click();
    else if(sheet == Sheet::History)
        requireChild<QPushButton>(play.window, "closeHistory")->click();
}

// How far into the game a picture of `round` is: a minute and a half a round, which for 26 rounds
// is about what New Game estimates, and the middle of the round shown.
std::chrono::seconds timeInto(unsigned int round)
{
    return std::chrono::seconds(90) * round - std::chrono::seconds(45);
}

void take(Play& play, const Shot& shot, const QString& dir)
{
    play.settle();

    const std::shared_ptr<const GameSnapshot> s = play.scene->lastSnapshot();
    REQUIRE(s != nullptr);

    // The timer is in the picture, and a real game's time is different on every run.
    holdTimerAt(play.window, timeInto(s->roundNumber));

    openSheet(play, shot.sheet);
    pump(200);

    const QPixmap picture = play.window.grab();
    const QString path = QDir(dir).filePath(QString::fromUtf8(shot.file));
    REQUIRE(picture.save(path));

    std::cout << path.toStdString() << ": " << play.where(shot.stop) << '\n';

    closeSheet(play, shot.sheet);

    // Every check comes after the save: a picture of the wrong moment is still the thing to look
    // at when working out why.
    INFO(shot.file << " shows " << describe(s));
    CHECK(s->roundNumber == shot.moment.round);
    CHECK(s->trickNumber == shot.moment.trick);
    CHECK(s->table.size() == shot.moment.onTable);
    CHECK(s->hand.size() == shot.moment.inHand);

    if(shot.stop == Stop::Bid || shot.stop == Stop::Card)
        CHECK(s->activeSeat == s->humanSeat);

    if(shot.follow)
    {
        CHECK(s->hasLeadSuit);
        CHECK(s->leadSuit == shot.follow->suit);
        CHECK(play.playable() == shot.follow->playable);
    }

    // Logical pixels: grab() returns device pixels.
    const QSize logical = picture.deviceIndependentSize().toSize();
    INFO("logical size " << logical.width() << "x" << logical.height());
    CHECK(logical == QSize(1920, 1080));
}

// Deals the game and plays it for you until every picture of the list is taken, in the order the
// game reaches them. Each is a settled moment, so the cards' motion is off.
void playStills(const Setup& setup, const std::vector<Shot>& shots, const QString& dir)
{
    for(std::size_t i = 1; i < shots.size(); i++)
        REQUIRE(shots[i - 1].decisions <= shots[i].decisions);

    MainWindow window;
    window.resize(1920, 1080);
    window.show();
    pump(200);

    deal(window, configFor(setup));

    Play play(window, setup.wait);
    play.scene->setMotion(motion::Pace::Off);

    std::size_t next = 0;

    while(next < shots.size())
    {
        const Stop stop = play.wait();

        if(shots[next].stop == stop && shots[next].decisions == play.decisions)
        {
            take(play, shots[next], dir);
            next++;

            if(next == shots.size())
                break;
        }

        // A game that ends before every picture is taken has passed a moment by.
        {
            INFO(shots[next].file << " was never reached: " << play.where(stop));
            REQUIRE(stop != Stop::GameOver);
        }

        play.answer(stop);
    }

    REQUIRE(window.close());
}

// The moments, from the survey: where each game's counted decisions land.
const std::vector<Shot> biddingShots = {
    { "bidding.png", Stop::Bid, 0, { 1, 0, 0, 8 } },
    // Three cards down and you last to play, with three of your six cards that may follow.
    { "your-turn.png",
      Stop::Card,
      3,
      { 1, 3, 3, 6 },
      Sheet::None,
      Follow{ romanian_whist::Suit::Diamonds, 3 } },
};

const std::vector<Shot> sixSeatShots = {
    { "forehead-notice.png", Stop::Notice, 0, { 1, 0, 0, 0 } },
    { "forehead-round.png", Stop::Bid, 0, { 1, 0, 0, 0 } },
    // Five cards down and you last to play, with two of your six cards that may follow.
    { "table-6-players.png",
      Stop::Card,
      108,
      { 20, 1, 5, 6 },
      Sheet::None,
      Follow{ romanian_whist::Suit::Spades, 2 } },
};

// Round 17's bid, with the sixteen rounds before it in the history.
const std::vector<Shot> historyShots = {
    { "round-history.png", Stop::Bid, 92, { 17, 0, 0, 5 }, Sheet::History },
    { "final-results.png", Stop::GameOver, 122, { 26, 1, 4, 0 } },
};

const std::vector<Shot> romanianBiddingShots = {
    { "bidding.png", Stop::Bid, 0, { 1, 0, 0, 8 } },
};

const std::vector<Shot> romanianShots = {
    { "rules.png", Stop::Bid, 0, { 1, 0, 0, 1 }, Sheet::Rules },
    { "round-summary.png", Stop::RoundSheet, 26, { 8, 5, 4, 0 } },
    { "final-results.png", Stop::GameOver, 122, { 26, 1, 4, 0 } },
};

// ---- the main menu and the setup dialog ----

// Holds the text caret lit while it lives, and gives the blinking back to the cases run after.
class SteadyCaret
{
public:
    SteadyCaret() : flashTime(QApplication::cursorFlashTime())
    {
        QApplication::setCursorFlashTime(0);
    }

    ~SteadyCaret() { QApplication::setCursorFlashTime(flashTime); }

    SteadyCaret(const SteadyCaret&) = delete;
    SteadyCaret& operator=(const SteadyCaret&) = delete;

private:
    int flashTime;
};

void takeMenuAndDialog(const QString& dir)
{
    {
        MainWindow window;
        window.resize(1920, 1080);
        window.show();
        pump(200);

        const QPixmap picture = window.grab();
        const QString path = QDir(dir).filePath(QStringLiteral("main-menu.png"));
        REQUIRE(picture.save(path));

        std::cout << path.toStdString() << ": the main menu page\n";

        CHECK(picture.deviceIndependentSize().toSize() == QSize(1920, 1080));
    }

    struct Dialog
    {
        const char* file;
        bool open;
    };

    // As it opens on a 1920 x 1080 screen, less a desktop's top bar, and with every section open.
    const qreal scale = newgame::scaleFor(1080 - 32);

    // The name field has the focus, and a caret that blinks is in the picture or not by the clock.
    const SteadyCaret caret;

    for(const Dialog& shot :
        { Dialog{ "new-game.png", false }, Dialog{ "new-game-options.png", true } })
    {
        // As a new player finds it, down to the pace and the wait; a fixed deal opens the
        // technical options by itself, so only the picture with every section open has one.
        newgame::Config config = configFor(historyGame);
        config.botSpeed = newgame::DefaultSpeed;
        config.moreOptions = shot.open;
        config.technicalOptions = shot.open;

        if(!shot.open)
            config.shuffleSeed.reset();

        NewGameDialog dialog(config, nullptr, Theme::dark(), scale);

        // The dialog draws fresh names as it opens: the config's are typed back in, so the
        // picture is the same on every run.
        for(std::size_t seat = 0; seat < config.bots.size(); seat++)
        {
            requireChild<QLineEdit>(dialog, QStringLiteral("botName%1").arg(seat))
                ->setText(QString::fromStdString(config.bots.at(seat).name));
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

// The window teaching the lesson, at its twelfth step: where the coach asks for your first bid.
void takeTutorial(const QString& dir)
{
    MainWindow window;
    window.resize(1920, 1080);
    window.show();
    window.activateWindow();
    REQUIRE(QTest::qWaitForWindowActive(&window));
    pump(200);

    // The same face for you on every run.
    driving::fixTheFace(window, 42);

    requireChild<QPushButton>(window, "tutorial")->click();
    driving::playLessonTo(window, 12);
    pump(150);

    const QPixmap picture = window.grab();
    const QString path = QDir(dir).filePath(QStringLiteral("tutorial.png"));
    REQUIRE(picture.save(path));

    std::cout << path.toStdString() << ": the tutorial's twelfth step\n";

    CHECK(picture.deviceIndependentSize().toSize() == QSize(1920, 1080));
}

// ---- the recordings ----

// Records a window as numbered pictures and the time each stays up. Play runs on the clock, so a
// frame is taken on each twelfth of a second that has come, and a late grab cannot slow playback.
// No assertion in the timer's slot: a throw out of one ends the binary.
class Recorder
{
public:
    Recorder(QWidget& recorded, QString framesDir) : window(recorded), dir(std::move(framesDir))
    {
        timer.setTimerType(Qt::PreciseTimer);
        timer.setInterval(10);

        QObject::connect(&timer, &QTimer::timeout, &timer, [this] { tick(); });
    }

    void start()
    {
        REQUIRE(QDir().mkpath(dir));

        const QStringList old = QDir(dir).entryList({ QStringLiteral("frame-*.png"),
                                                      QStringLiteral("frames.txt") },
                                                    QDir::Files);

        for(const QString& name : old)
            QFile::remove(QDir(dir).filePath(name));

        clock.start();
        tick();
        timer.start();
    }

    // Takes a last frame, so what the recording ends on is what the window ended on, and writes
    // the list ffmpeg reads.
    void stop()
    {
        timer.stop();

        const qint64 ended = clock.elapsed();
        save(std::max(ended * framesPerSecond / 1000, lastSlot + 1));

        REQUIRE_FALSE(frames.empty());

        QFile list(QDir(dir).filePath(QStringLiteral("frames.txt")));
        REQUIRE(list.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate));

        QTextStream out(&list);
        out << "ffconcat version 1.0\n";

        for(std::size_t i = 0; i < frames.size(); i++)
        {
            // The last picture is held for a second past the end; the demuxer takes its time
            // only from a repeat of its file below.
            const qint64 next = i + 1 < frames.size() ? frames[i + 1].slot
                                                      : lastSlot + framesPerSecond;

            out << "file '" << frames[i].name << "'\n"
                << "duration "
                << QString::number(static_cast<double>(next - frames[i].slot) / framesPerSecond,
                                   'f', 6)
                << '\n';
        }

        out << "file '" << frames.back().name << "'\n";
        out.flush();

        const qint64 total = lastSlot + 1;

        std::cout << dir.toStdString() << ": " << frames.size() << " frames saved, " << skipped
                  << " the same as the one before, " << late << " of " << total
                  << " slots without a grab, slowest grab " << slowest << " ms, " << ended / 1000.0
                  << " s of play\n";

        CHECK(unsaved == 0);
    }

private:
    struct Frame
    {
        qint64 slot;
        QString name;
    };

    static constexpr qint64 framesPerSecond = 12;

    void tick()
    {
        const qint64 began = clock.elapsed();
        const qint64 slot = began * framesPerSecond / 1000;

        if(slot == lastSlot)
            return;

        if(lastSlot >= 0)
            late += static_cast<int>(slot - lastSlot - 1);

        save(slot);
        slowest = std::max(slowest, clock.elapsed() - began);
    }

    // A frame equal to the last one is not saved again: it is only listed for longer.
    void save(qint64 slot)
    {
        lastSlot = slot;

        const QImage image = window.grab()
                                 .toImage()
                                 .scaled(QSize(1280, 720), Qt::IgnoreAspectRatio,
                                         Qt::SmoothTransformation)
                                 .convertToFormat(QImage::Format_RGB32);

        if(!frames.empty() && image == previous)
        {
            skipped++;
            return;
        }

        const QString name = QStringLiteral("frame-%1.png")
                                 .arg(static_cast<int>(frames.size() + 1), 5, 10, QLatin1Char('0'));

        // A high quality is a light, fast compression, which a grab at twelve a second has to be.
        if(!image.save(QDir(dir).filePath(name), "PNG", 85))
            unsaved++;

        previous = image;
        frames.push_back({ slot, name });
    }

    QWidget& window;
    QString dir;
    QTimer timer;
    QElapsedTimer clock;

    QImage previous;
    std::vector<Frame> frames;
    qint64 lastSlot = -1;
    qint64 slowest = 0;
    int skipped = 0;
    int late = 0;
    int unsaved = 0;
};

// Plays the history game at the fastest pace to your bid in round 8. Settings then sets the pace
// a player meets, which also puts the cards' motion back, and the bid and the first `tricks`
// tricks are recorded, you pointing at each bid and card before making it.
void recordGameplay(const QString& framesDir, unsigned int tricks)
{
    // Not held at the round sheets, so the recording goes on by itself; the deal is the same.
    Setup setup = historyGame;
    setup.wait = false;

    MainWindow window;
    window.resize(1920, 1080);
    window.show();
    pump(200);

    deal(window, configFor(setup));

    Play play(window, setup.wait);
    play.scene->setMotion(motion::Pace::Off);

    for(;;)
    {
        const Stop stop = play.wait();

        if(stop == Stop::Bid && play.decisions == recordedFrom)
            break;

        play.answer(stop);
    }

    {
        const std::shared_ptr<const GameSnapshot> s = play.scene->lastSnapshot();
        INFO("the recording starts at " << describe(s));
        REQUIRE(s != nullptr);
        CHECK(s->roundNumber == 8u);
        CHECK(s->hand.size() == 5u);
    }

    play.setSpeed(newgame::DefaultSpeed);
    REQUIRE(play.scene->motionPace() == motion::Pace::Normal);
    play.settle();

    Recorder recorder(window, framesDir);
    recorder.start();
    pump(1200);

    for(;;)
    {
        const Stop stop = play.wait();

        // The next trick's card is asked for once the last one wanted has been swept up.
        if(stop == Stop::Card && play.scene->lastSnapshot()->trickNumber > tricks)
            break;

        play.answer(stop, true);
    }

    pump(1200);
    recorder.stop();

    REQUIRE(window.close());
}

// The six computers, from the deal to the first round's sheet.
void recordWatching(const QString& framesDir)
{
    MainWindow window;
    window.resize(1920, 1080);
    window.show();
    pump(200);

    deal(window, configFor(watchingGame));

    Play play(window, watchingGame.wait);

    Recorder recorder(window, framesDir);
    recorder.start();

    REQUIRE(pumpUntil(180000, [&play] { return play.roundSheet->isVisible(); }));

    pump(2500);
    recorder.stop();

    REQUIRE(window.close());
}

// ---- the survey ----

// Plays a game to its end printing every stop, for choosing the seeds and the decision counts
// above: `WHIST_README_SEED=7 desktop_tests "[.readme-survey]"`.
void survey(const char* name, Setup setup)
{
    if(!qEnvironmentVariableIsEmpty("WHIST_README_SEED"))
        setup.seed = qEnvironmentVariable("WHIST_README_SEED").toUInt();

    MainWindow window;
    window.resize(1920, 1080);
    window.show();
    pump(200);

    deal(window, configFor(setup));

    Play play(window, setup.wait);
    play.scene->setMotion(motion::Pace::Off);

    for(;;)
    {
        const Stop stop = play.wait();
        const std::string here = play.where(stop);
        const int decision = play.decisions;

        if(stop == Stop::GameOver)
        {
            std::cout << "survey " << name << " seed " << setup.seed << " d=" << decision << ' '
                      << here << '\n';
            break;
        }

        const std::string done = play.answer(stop);

        std::cout << "survey " << name << " seed " << setup.seed << " d=" << decision << ' ' << here
                  << " -> " << done << '\n';
    }

    REQUIRE(window.close());
}
}

TEST_CASE("Survey of the games the README's pictures come from", "[.readme-survey]")
{
    survey("bidding", biddingGame);
    survey("six", sixSeatGame);
    survey("history", historyGame);
}

TEST_CASE("The README's stills", "[.readme][.readme-stills]")
{
    const QString dir = outputDirectory();
    const QString romanianDir = QDir(dir).filePath(QStringLiteral("ro"));

    REQUIRE(QDir().mkpath(dir));
    REQUIRE(QDir().mkpath(romanianDir));

    playStills(biddingGame, biddingShots, dir);
    playStills(sixSeatGame, sixSeatShots, dir);
    playStills(historyGame, historyShots, dir);
    takeMenuAndDialog(dir);
    takeTutorial(dir);

    // Installed after the English games, and taken out again with the scope.
    const RomanianTranslation romanian;

    playStills(biddingGame, romanianBiddingShots, romanianDir);
    playStills(historyGame, romanianShots, romanianDir);
}

TEST_CASE("The README's recording of a game played", "[.readme][.readme-gameplay]")
{
    recordGameplay(framesDirectory("gameplay"), 3);
}

TEST_CASE("The README's recording of a game played in Romanian", "[.readme][.readme-gameplay-ro]")
{
    const RomanianTranslation romanian;

    recordGameplay(framesDirectory("ro-gameplay"), 2);
}

TEST_CASE("The README's recording of a game watched", "[.readme][.readme-watching]")
{
    recordWatching(framesDirectory("watching"));
}
