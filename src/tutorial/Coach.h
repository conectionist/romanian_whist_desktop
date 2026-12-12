#ifndef COACH_H
#define COACH_H

// The tutorial's teacher: 45 steps, each started by something in the stepped game and ended by one
// press. It owns no widget and reads no scene: the window feeds it what happens and shows what it
// says. The game is held at each callback until the coach lets it go, and nothing is timed.

#include "engine/GameStep.h"
#include "engine/Prompts.h"

#include <romanian_whist/Card.h>

#include <QObject>
#include <QString>

#include <cstddef>
#include <optional>
#include <vector>

namespace tutorial
{

// Something on the screen a step can light, by name. The window turns each into a rectangle.
enum class Part
{
    Hand,
    HandCard, // one card of your hand: `index` is its slot
    BidStrip,
    BidButton, // one bid: `index` is the bid
    Trump,
    PlayerCard, // a seat's name panel: `seat`
    OpenCards,  // a seat's open cards: `seat`
    OpenCard,   // one card among them: `seat`, `card`
    TableCard,  // a seat's card on the felt: `seat`
    TableCards, // every card on the felt
    LeadMark,
    RoundPanel,
    CardsDealt, // the words on the round panel that say how many cards are dealt
    Scoreboard, // with its tab
    RunColumn,  // the scoreboard's run column: its heading and a cell for each player
    TrickPanel,
    LastTrickButton,
    LastTrickSheet,
    LastTrickClose,
    RoundResults,
    RoundRow, // one player's row of the round's results: `seat`
    RoundContinue,
    Standings,
    FinalHistory, // the Round history button of the final results
    FinalNewGame,
    FinalMainMenu,
    MenuBar
};

struct Spot
{
    Part part = Part::Hand;
    int seat = -1;

    // For OpenCard and HandCard in the step definitions: the card `seat` plays in this trick,
    // from the lesson. Resolved into `card` when the step is shown.
    unsigned int trick = 0;

    std::optional<romanian_whist::Card> card;
    int index = -1;

    // A gold ring round it, over the light.
    bool ring = false;
};

// How a step ends. Everything but Next is a click the step asks for.
enum class Ending
{
    Next,
    Bid,       // your bid, by a click or its key
    Card,      // a card of yours, by a click or its key
    LastTrick, // the Last trick button
    Close,     // the Last trick sheet's Close
    Continue,  // the round results' Continue
    Finish     // either button of the final results: New Game or Main menu
};

// What starts a step.
struct Trigger
{
    enum class Kind
    {
        After,      // the step before it ended
        Game,       // the game is held in this callback
        BetPrompt,  // you are asked to bid
        CardPrompt, // you are asked for a card, in `trick`
        LastTrickSheet
    };

    Kind kind = Kind::After;
    StepKind step = StepKind::GameStarted;

    // For Game: -1 and 0 match any seat and any trick. For CardPrompt, the trick.
    int seat = -1;
    unsigned int trick = 0;
};

// A word a step's text takes in at its %1, %2, ... in the order listed.
enum class Word
{
    Seat0,
    Seat1,
    Seat3,
    BidHeading,
    TakenHeading,
    PointsHeading,
    RunHeading
};

// One step as data. `title` and `body` are the English sources, which the `tutorial` context
// translates.
struct StepDef
{
    Trigger when;
    Ending ending = Ending::Next;
    std::vector<Spot> lit;
    const char* title = "";
    const char* body = "";
    std::vector<Word> words;
};

[[nodiscard]] const std::vector<StepDef>& definitions();

// What the window shows: one step, in the words of the language running.
struct Step
{
    int number = 0; // 1-based
    int count = 0;
    QString title;
    QString body;
    std::vector<Spot> lit;

    // The spots a click goes through to, for a step that asks for one. Empty for Next.
    std::vector<Spot> click;

    Ending ending = Ending::Next;
};

class Coach : public QObject
{
    Q_OBJECT

public:
    // `names` are the four seats' names, by seat. The lesson is lesson().
    explicit Coach(std::vector<QString> names, QObject* parent = nullptr);

    // The coach's own words, which every bubble carries.
    [[nodiscard]] static QString nextLabel();
    [[nodiscard]] static QString leaveLabel();
    [[nodiscard]] static QString stepLabel(int number, int count);

    // What happens in the game. A step reached is held until the coach lets it go through
    // releaseRequested(), and each is let go once: at once when it is not what the next step
    // waits for, otherwise when the step it starts has ended.
    void gameStep(GameStep step);
    void betPrompted();
    void cardPrompted(const PlayPrompt& prompt);

    // Whether the table is still moving cards: a step that follows a card waits for it to land.
    void motion(bool moving);

    // The Last trick sheet is open.
    void lastTrickShown();

    // What the player presses. Next ends a step that ends with Next and does nothing otherwise.
    void next();
    void leave();

    // A click or key that would answer the step on show. True, and the step ended, when it is
    // the one the step asks for; false and nothing done for any other.
    [[nodiscard]] bool takeBid(unsigned int bet);
    [[nodiscard]] bool takeCard(romanian_whist::Card card);
    [[nodiscard]] bool take(Ending click);

    // The step on show, or none while the coach waits for the game or the table.
    [[nodiscard]] const Step* current() const { return onShow ? &*onShow : nullptr; }

    // Whether the last step has ended, or Leave was pressed.
    [[nodiscard]] bool isOver() const { return over; }

signals:
    void stepShown(const tutorial::Step& step);

    // The step on show ended and nothing replaces it yet.
    void stepHidden();

    // Let the held game step go: the window calls GameController::releaseStep().
    void releaseRequested();

    // The last step ended.
    void lessonFinished();

    // Leave tutorial was pressed.
    void leaveRequested();

private:
    [[nodiscard]] bool triggered(const Trigger& when) const;
    void fire();
    void present();
    void advance();
    void release();

    [[nodiscard]] QString fill(const char* source, const std::vector<Word>& words) const;
    [[nodiscard]] Step build(std::size_t index) const;
    [[nodiscard]] Spot resolved(Spot spot) const;

    std::vector<QString> names;

    // The step being waited for, or on show.
    std::size_t at = 0;
    std::optional<Step> onShow;

    // A game step is held, and the coach owes it a release.
    bool holding = false;
    GameStep lastStep;

    // The step's trigger has come and the table is still moving.
    bool due = false;
    bool moving = false;

    bool betAsked = false;
    std::optional<std::vector<romanian_whist::Card>> hand;
    unsigned int handTrick = 0;
    bool sheetShown = false;

    bool over = false;
};

} // namespace tutorial

#endif
